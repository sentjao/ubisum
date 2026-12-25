using Weasel.Core;
using Weasel.Postgresql;
using Weasel.Postgresql.Functions;
using Weasel.Postgresql.Tables;
using Weasel.Postgresql.Views;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The start's sorting table, one test per row (Kernel spec 11.1, 11.2; row 1.12b, point 4; the author, 20.12), over
/// Weasel's own deltas of table models built in code: no database.
/// </summary>
public sealed class SchemaChangeSortingTests
{
    private static readonly Migrator _migrator = new PostgresqlMigrator();

    // --- a whole new object: at start

    [Fact]
    public void A_new_table_is_created_at_start_with_its_indexes_and_constraints_never_concurrently()
    {
        var table = Widgets();
        table.AddColumn("serial", "text").AddIndex(index => index.IsConcurrent = true);
        table.CheckConstraints.Add(new TableCheckConstraint("ck_widgets_name", "length(name) > 0"));

        var change = Assert.Single(Sort(new TableDelta(table, null)));

        Assert.Equal(SchemaChangeKind.AtStart, change.Kind);
        Assert.Equal("s.widgets: the new table", change.ToString());
        Assert.Contains("CREATE TABLE IF NOT EXISTS s.widgets", change.Sql, StringComparison.Ordinal);
        Assert.Contains("ck_widgets_name", change.Sql, StringComparison.Ordinal);
        Assert.Contains("CREATE INDEX idx_widgets_serial ON s.widgets", change.Sql, StringComparison.Ordinal);
        Assert.DoesNotContain("CONCURRENTLY", change.Sql, StringComparison.Ordinal);
        Assert.True(table.Indexes.Single().IsConcurrent);   // the model is left as it was
    }

    [Fact]
    public void A_new_tables_foreign_key_to_a_table_created_after_it_comes_last()
    {
        var first = new Table("s.first");
        first.AddColumn("id", "uuid").AsPrimaryKey();
        first.AddColumn("second_id", "uuid").ForeignKeyTo("s.second", "id", "fk_first_second");
        var second = new Table("s.second");
        second.AddColumn("id", "uuid").AsPrimaryKey();
        var migration = new SchemaMigration([new TableDelta(first, null), new TableDelta(second, null)]);

        var changes = SchemaChangeSorting.Sort(migration.Deltas, _migrator);

        Assert.Equal(
            ["s.first: the new table", "s.second: the new table", "s.first: the new table's foreign keys to tables created after it"],
            changes.Select(change => change.ToString()));
        Assert.DoesNotContain("fk_first_second", changes[0].Sql, StringComparison.Ordinal);
        Assert.Contains("fk_first_second", changes[2].Sql, StringComparison.Ordinal);
        Assert.All(changes, change => Assert.Equal(SchemaChangeKind.AtStart, change.Kind));
    }

    [Fact]
    public void A_new_function_is_created_at_start()
    {
        var change = Assert.Single(Sort(new FunctionDelta(CountFunction("1"), null)));

        Assert.Equal(SchemaChangeKind.AtStart, change.Kind);
        Assert.Equal("s.widget_count: the new function", change.ToString());
        Assert.Contains("CREATE OR REPLACE FUNCTION s.widget_count()", change.Sql, StringComparison.OrdinalIgnoreCase);
    }

    [Fact]
    public void A_new_sequence_is_created_at_start()
    {
        var change = Assert.Single(Sort(new SchemaObjectDelta(new Sequence("s.widget_numbers"), SchemaPatchDifference.Create)));

        Assert.Equal(SchemaChangeKind.AtStart, change.Kind);
        Assert.Contains("CREATE SEQUENCE s.widget_numbers", change.Sql, StringComparison.OrdinalIgnoreCase);
    }

    // --- an addable column, a non-unique index on an existing table: at start

    [Fact]
    public void A_new_nullable_column_and_one_with_a_default_are_added_at_start()
    {
        var expected = Widgets();
        expected.AddColumn("colour", "text");
        expected.AddColumn("size", "integer").NotNull().DefaultValue(0);

        var changes = Sort(new TableDelta(expected, Widgets()));

        Assert.Equal(
            ["alter table s.widgets add column colour text NULL;", "alter table s.widgets add column size integer NOT NULL DEFAULT 0;"],
            changes.Select(change => change.Sql));
        Assert.All(changes, change => Assert.Equal(SchemaChangeKind.AtStart, change.Kind));
    }

    [Fact]
    public void A_new_non_unique_index_on_an_existing_table_is_created_at_start_not_concurrently()
    {
        var expected = Widgets();
        expected.Indexes.Add(new IndexDefinition("ix_widgets_name") { Columns = ["name"], IsConcurrent = true });

        var change = Assert.Single(Sort(new TableDelta(expected, Widgets())));

        Assert.Equal(SchemaChangeKind.AtStart, change.Kind);
        Assert.Equal("CREATE INDEX ix_widgets_name ON s.widgets USING btree (name);", change.Sql);
    }

    // --- restricting what the old revision writes: post-lease step 0

    [Fact]
    public void A_new_unique_index_on_an_existing_table_is_left_for_step_zero_with_its_SQL_never_concurrently()
    {
        var expected = Widgets();
        expected.Indexes.Add(new IndexDefinition("ux_widgets_name") { Columns = ["name"], IsUnique = true, IsConcurrent = true });

        var sql = AssertStepZero("s.widgets: the new unique index \"ux_widgets_name\"", new TableDelta(expected, Widgets()));

        Assert.Contains("CREATE UNIQUE INDEX ux_widgets_name ON s.widgets", sql, StringComparison.Ordinal);
        Assert.DoesNotContain("CONCURRENTLY", sql, StringComparison.Ordinal);
    }

    [Fact]
    public void A_new_foreign_key_on_an_existing_table_is_left_for_step_zero_with_its_SQL()
    {
        var sql = AssertStepZero(
            "s.widgets: the new foreign key \"fk_widgets_owner\"",
            new TableDelta(WidgetsWithOwner(linkedTo: "s.owners"), WidgetsWithOwner()));

        Assert.Contains("ALTER TABLE s.widgets", sql, StringComparison.Ordinal);
        Assert.Contains("ADD CONSTRAINT fk_widgets_owner FOREIGN KEY(owner_id)", sql, StringComparison.Ordinal);
        Assert.Contains("REFERENCES s.owners(id)", sql, StringComparison.Ordinal);
    }

    [Fact]
    public void A_new_check_on_an_existing_table_is_left_for_step_zero_with_its_SQL()
    {
        var expected = Widgets();
        expected.CheckConstraints.Add(new TableCheckConstraint("ck_widgets_name", "length(name) > 0"));

        var sql = AssertStepZero("s.widgets: the new check \"ck_widgets_name\"", new TableDelta(expected, Widgets()));

        Assert.Equal("alter table s.widgets add CONSTRAINT ck_widgets_name CHECK (length(name) > 0);", sql);
    }

    [Fact]
    public void A_changed_function_is_left_for_step_zero_as_a_drop_and_a_create()
    {
        var sql = AssertStepZero("s.widget_count: the function changed", new FunctionDelta(CountFunction("2"), CountFunction("1")));

        Assert.Contains("drop function", sql, StringComparison.OrdinalIgnoreCase);
        Assert.Contains("SELECT 2", sql, StringComparison.Ordinal);
        Assert.True(
            sql.IndexOf("drop function", StringComparison.OrdinalIgnoreCase) < sql.IndexOf("SELECT 2", StringComparison.Ordinal),
            sql);
    }

    // --- the order step 0 applies them in

    [Fact]
    public void The_changes_taken_at_start_come_before_those_left_for_step_zero_and_the_deferred_foreign_keys_last()
    {
        var widgets = Widgets();
        widgets.AddColumn("colour", "text");
        widgets.Indexes.Add(new IndexDefinition("ux_widgets_name") { Columns = ["name"], IsUnique = true });
        var first = new Table("s.first");
        first.AddColumn("id", "uuid").AsPrimaryKey();
        first.AddColumn("second_id", "uuid").ForeignKeyTo("s.second", "id", "fk_first_second");
        var second = new Table("s.second");
        second.AddColumn("id", "uuid").AsPrimaryKey();

        var migration = new SchemaMigration(
        [
            new TableDelta(widgets, Widgets()),
            new FunctionDelta(CountFunction("2"), CountFunction("1")),
            new TableDelta(first, null),
            new TableDelta(second, null),
        ]);

        var changes = SchemaChangeSorting.Sort(migration.Deltas, _migrator);

        Assert.Equal(
            [
                "s.widgets: the new column \"colour\"",
                "s.first: the new table",
                "s.second: the new table",
                "s.widgets: the new unique index \"ux_widgets_name\"",
                "s.widget_count: the function changed",
                "s.first: the new table's foreign keys to tables created after it",
            ],
            changes.Select(change => change.ToString()));
    }

    // --- a column that cannot be added: the start refused

    [Fact]
    public void A_new_NOT_NULL_column_without_a_default_refuses_the_start_naming_it()
    {
        var expected = Widgets();
        expected.AddColumn("weight", "integer").NotNull();

        AssertOne(
            SchemaChangeKind.RefusesTheStart,
            "s.widgets: the new column \"weight\" is NOT NULL without a default: it cannot be added to an existing table",
            new TableDelta(expected, Widgets()));
    }

    // --- a change: skipped, Warning

    [Fact]
    public void A_changed_column_type_is_skipped_as_a_change()
    {
        var actual = Widgets("varchar(20)");

        AssertOne(
            SchemaChangeKind.SkippedChange,
            "s.widgets: the column \"name\" changed: varchar(20) in the database, text in the model",
            new TableDelta(Widgets(), actual));
    }

    [Fact]
    public void A_changed_index_is_skipped_as_a_change()
    {
        var expected = Widgets();
        expected.Indexes.Add(new IndexDefinition("ix_widgets_name") { Columns = ["name", "id"] });
        var actual = Widgets();
        actual.Indexes.Add(new IndexDefinition("ix_widgets_name") { Columns = ["name"] });

        AssertOne(SchemaChangeKind.SkippedChange, "s.widgets: the index \"ix_widgets_name\" changed", new TableDelta(expected, actual));
    }

    [Fact]
    public void A_changed_foreign_key_is_skipped_as_a_change()
    {
        AssertOne(
            SchemaChangeKind.SkippedChange,
            "s.widgets: the foreign key \"fk_widgets_owner\" changed",
            new TableDelta(WidgetsWithOwner(linkedTo: "s.new_owners"), WidgetsWithOwner(linkedTo: "s.owners")));
    }

    [Fact]
    public void A_changed_check_is_skipped_as_a_change()
    {
        var expected = Widgets();
        expected.CheckConstraints.Add(new TableCheckConstraint("ck_widgets_name", "length(name) > 1"));
        var actual = Widgets();
        actual.CheckConstraints.Add(new TableCheckConstraint("ck_widgets_name", "length(name) > 0"));

        AssertOne(SchemaChangeKind.SkippedChange, "s.widgets: the check \"ck_widgets_name\" changed", new TableDelta(expected, actual));
    }

    [Fact]
    public void A_changed_primary_key_is_skipped_as_a_change()
    {
        var actual = Widgets();
        actual.PrimaryKeyName = "pk_widgets_old";

        AssertOne(SchemaChangeKind.SkippedChange, "s.widgets: the primary key changed", new TableDelta(Widgets(), actual));
    }

    // --- extras and declared removals: skipped, Information

    [Fact]
    public void An_extra_column_index_and_foreign_key_stay()
    {
        var actual = WidgetsWithOwner(linkedTo: "s.owners");
        actual.Indexes.Add(new IndexDefinition("ix_widgets_owner") { Columns = ["owner_id"] });

        var changes = Sort(new TableDelta(Widgets(), actual));

        Assert.Equal(
            [
                "s.widgets: the column \"owner_id\" is not in the model: it stays",
                "s.widgets: the index \"ix_widgets_owner\" is not in the model: it stays",
                "s.widgets: the foreign key \"fk_widgets_owner\" is not in the model: it stays",
            ],
            changes.Select(change => change.ToString()));
        Assert.All(changes, change => Assert.Equal(SchemaChangeKind.SkippedOther, change.Kind));
    }

    [Fact]
    public void A_removal_the_model_declares_is_left_for_the_declared_drops() =>
        AssertOne(
            SchemaChangeKind.SkippedOther,
            "s.widget_count: a removal the model declares: left for the declared drops",
            new FunctionDelta(Function.ForRemoval("s.widget_count"), CountFunction("1")));

    // --- outside the table, and no difference

    [Fact]
    public void A_kind_outside_the_table_is_skipped_as_a_change()
    {
        var view = new View("s.widget_names", "select name from s.widgets");

        AssertOne(
            SchemaChangeKind.SkippedChange,
            "s.widget_names: a View (Create): outside the start's sorting table",
            new SchemaObjectDelta(view, SchemaPatchDifference.Create));
    }

    [Fact]
    public void An_unchanged_object_has_no_change() =>
        Assert.Empty(Sort(new TableDelta(Widgets(), Widgets()), new FunctionDelta(CountFunction("1"), CountFunction("1"))));

    private static IReadOnlyList<SchemaChange> Sort(params ISchemaObjectDelta[] deltas) =>
        SchemaChangeSorting.Sort(deltas, _migrator);

    private static void AssertOne(SchemaChangeKind kind, string text, ISchemaObjectDelta delta)
    {
        var change = Assert.Single(Sort(delta));
        Assert.Equal(kind, change.Kind);
        Assert.Equal(text, change.ToString());
        Assert.Null(change.Sql);
    }

    /// <summary>The one change, left for step 0 and carrying its SQL (row 1.12c): its SQL.</summary>
    private static string AssertStepZero(string text, ISchemaObjectDelta delta)
    {
        var change = Assert.Single(Sort(delta));
        Assert.Equal(SchemaChangeKind.AtStepZero, change.Kind);
        Assert.Equal(text, change.ToString());
        return Assert.IsType<string>(change.Sql);
    }

    /// <summary>The test's table as both sides know it: <c>s.widgets (id uuid primary key, name …)</c>.</summary>
    private static Table Widgets(string nameType = "text")
    {
        var table = new Table("s.widgets");
        table.AddColumn("id", "uuid").AsPrimaryKey();
        table.AddColumn("name", nameType);
        return table;
    }

    /// <summary>The table with an owner's column, and its foreign key when <paramref name="linkedTo"/> is given.</summary>
    private static Table WidgetsWithOwner(string? linkedTo = null)
    {
        var table = Widgets();
        var owner = table.AddColumn("owner_id", "uuid");
        if (linkedTo is not null)
        {
            owner.ForeignKeyTo(linkedTo, "id", "fk_widgets_owner");
        }

        return table;
    }

    private static Function CountFunction(string result) =>
        Function.ForSql($"CREATE OR REPLACE FUNCTION s.widget_count() RETURNS integer LANGUAGE sql AS $$ SELECT {result} $$;");
}
