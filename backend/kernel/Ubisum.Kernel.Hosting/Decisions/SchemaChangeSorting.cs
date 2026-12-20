using Weasel.Core;
using Weasel.Postgresql;
using Weasel.Postgresql.Functions;
using Weasel.Postgresql.Tables;
using Weasel.Postgresql.Tables.Partitioning;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The start's sorting table (Kernel spec 11.1, 11.2; row 1.12b, points 3–4; the author, 20.12): Weasel reads the
/// catalog and writes the SQL, the Kernel only chooses. Each delta's public <c>Expected</c> / <c>Actual</c> models are
/// compared by name, as Weasel 9.51 compares them (<c>OrdinalIgnoreCase</c>; columns by <see cref="TableColumn.Equals(object)"/>,
/// indexes by <see cref="IndexDefinition.Matches"/>, foreign keys by <c>Equals</c>, checks by
/// <see cref="TableCheckConstraint.Matches"/>), and each item sorted:
/// <list type="table">
/// <listheader><term>The difference</term><description>Goes</description></listheader>
/// <item><term>a whole new object — a table with its indexes and constraints, a function, a sequence, a schema</term><description>at start</description></item>
/// <item><term>a new column that can be added (nullable, a default, computed); a new non-unique index</term><description>at start</description></item>
/// <item><term>a new unique index, foreign key or check on an existing table; a changed function</term><description>to post-lease step 0</description></item>
/// <item><term>a new column that cannot be added (NOT NULL, no default)</term><description>refuses the start</description></item>
/// <item><term>a changed column, index, foreign key, check or primary key</term><description>skipped, <c>Warning</c></description></item>
/// <item><term>an extra column, index or foreign key; a declared removal; storage parameters, partitions</term><description>skipped, <c>Information</c></description></item>
/// </list>
/// Outside the table (flagged, the author's review): a view, a trigger, a type, an extension or a stored procedure is
/// skipped with a <c>Warning</c>. Pure: it reads the models and writes text through Weasel's writers, opening nothing;
/// the same function serves post-lease step 0 (plan row 1.12c), which applies the items of both first rows again and
/// those of the third: each carries its SQL.
/// </summary>
internal static class SchemaChangeSorting
{
    /// <summary>The object named by the missing schemas' item.</summary>
    public const string Schemas = "schemas";

    /// <summary>
    /// Every difference of <paramref name="deltas"/>, in the order its SQL runs: the missing schemas first, then each
    /// object's items in the deltas' order — those taken at start before those left for step 0, so that step 0, which
    /// applies both, never adds a constraint before the table or column it needs — the foreign keys to tables created
    /// later last.
    /// </summary>
    /// <param name="deltas">Weasel's deltas of the capability's objects, read on the DDL connection.</param>
    /// <param name="migrator">The store's migrator, whose writers write the SQL.</param>
    public static IReadOnlyList<SchemaChange> Sort(IEnumerable<ISchemaObjectDelta> deltas, Migrator migrator)
    {
        var schemas = new List<SchemaChange>();
        var objects = new List<SchemaChange>();
        var deferred = new List<SchemaChange>();
        foreach (var delta in deltas.Where(delta => delta.Difference != SchemaPatchDifference.None))
        {
            switch (delta)
            {
                case { SchemaObject: SchemaExistenceCheck }:
                    schemas.Add(AtStart(Schemas, "the missing schemas", Write(writer => delta.WriteUpdate(migrator, writer))));
                    break;
                case TableDelta { Actual: null } table:
                    objects.Add(NewTable(table, migrator));
                    deferred.AddRange(DeferredForeignKeys(table, migrator));
                    break;
                case TableDelta table:
                    objects.AddRange(ExistingTable(table, migrator));
                    break;
                case FunctionDelta function:
                    objects.Add(Function(function, migrator));
                    break;
                case { SchemaObject: Sequence sequence, Difference: SchemaPatchDifference.Create }:
                    objects.Add(AtStart(NameOf(sequence), "the new sequence", Write(writer => sequence.WriteCreateStatement(migrator, writer))));
                    break;
                default:
                    objects.Add(OutsideTheTable(delta));
                    break;
            }
        }

        return
        [
            .. schemas,
            .. objects.Where(change => change.Kind != SchemaChangeKind.AtStepZero),
            .. objects.Where(change => change.Kind == SchemaChangeKind.AtStepZero),
            .. deferred,
        ];
    }

    // A whole new table with its indexes and constraints, unknown to the old revision. A concurrent index cannot be
    // created inside a transaction, and a new table needs no concurrency: written without it (flagged).
    private static SchemaChange NewTable(TableDelta delta, Migrator migrator)
    {
        var concurrent = delta.Expected.Indexes.Where(index => index.IsConcurrent).ToList();
        concurrent.ForEach(index => index.IsConcurrent = false);
        try
        {
            return AtStart(NameOf(delta.Expected), "the new table", Write(writer => delta.WriteCreateWithoutDeferredForeignKeys(migrator, writer)));
        }
        finally
        {
            concurrent.ForEach(index => index.IsConcurrent = true);
        }
    }

    // Weasel defers a new table's foreign key to a table created after it: written once every table is.
    private static IEnumerable<SchemaChange> DeferredForeignKeys(TableDelta delta, Migrator migrator) =>
        delta.HasDeferredForeignKeys
            ? [AtStart(NameOf(delta.Expected), "the new table's foreign keys to tables created after it", Write(writer => delta.WriteDeferredForeignKeys(migrator, writer)))]
            : [];

    private static IReadOnlyList<SchemaChange> ExistingTable(TableDelta delta, Migrator migrator)
    {
        var expected = delta.Expected;
        var actual = delta.Actual!;
        var name = NameOf(expected);
        List<SchemaChange> changes =
        [
            .. Columns(name, expected, actual),
            .. Indexes(name, expected, actual),
            .. ForeignKeys(name, expected, actual, migrator),
            .. Checks(name, expected, actual),
        ];
        if (delta.PrimaryKeyDifference != SchemaPatchDifference.None)
        {
            changes.Add(SkippedChange(name, "the primary key changed"));
        }

        if (delta.PartitionDelta != PartitionDelta.None || delta.MissingPartitions.Length > 0)
        {
            changes.Add(SkippedOther(name, "the partitions differ"));
        }

        if (changes.Count == 0)
        {
            changes.Add(delta.Difference == SchemaPatchDifference.Invalid
                ? SkippedChange(name, delta.InvalidReason ?? "a change Weasel cannot apply in place")
                : SkippedOther(name, "another difference: its storage parameters, or a column's default or nullability"));
        }

        return changes;
    }

    private static IEnumerable<SchemaChange> Columns(string name, Table expected, Table actual)
    {
        foreach (var column in expected.Columns)
        {
            var existing = Find(actual.Columns, column.Name, item => item.Name);
            if (existing is null)
            {
                yield return column.CanAdd()
                    ? AtStart(name, $"the new column \"{column.Name}\"", column.AddColumnSql(expected))
                    : new SchemaChange(
                        SchemaChangeKind.RefusesTheStart,
                        name,
                        $"the new column \"{column.Name}\" is NOT NULL without a default: it cannot be added to an existing table");
            }
            else if (!column.Equals(existing))
            {
                yield return SkippedChange(name, $"the column \"{column.Name}\" changed: {existing.Type} in the database, {column.Type} in the model");
            }
        }

        foreach (var extra in Extras(actual.Columns, expected.Columns, item => item.Name))
        {
            yield return SkippedOther(name, $"the column \"{extra.Name}\" is not in the model: it stays");
        }
    }

    private static IEnumerable<SchemaChange> Indexes(string name, Table expected, Table actual)
    {
        var declared = expected.Indexes.Where(index => !expected.HasIgnoredIndex(index.Name)).ToList();
        foreach (var index in declared)
        {
            var existing = Find(actual.Indexes, index.Name, item => item.Name);
            if (existing is null)
            {
                var sql = index.ToCreateSql(expected, concurrently: false);
                yield return index.IsUnique
                    ? AtStepZero(name, $"the new unique index \"{index.Name}\"", sql)
                    : AtStart(name, $"the new index \"{index.Name}\"", sql);
            }
            else if (!index.Matches(existing, expected))
            {
                yield return SkippedChange(name, $"the index \"{index.Name}\" changed");
            }
        }

        var undeclared = actual.Indexes.Where(index => !expected.HasIgnoredIndex(index.Name));
        foreach (var extra in Extras(undeclared, declared, item => item.Name))
        {
            yield return SkippedOther(name, $"the index \"{extra.Name}\" is not in the model: it stays");
        }
    }

    private static IEnumerable<SchemaChange> ForeignKeys(string name, Table expected, Table actual, Migrator migrator)
    {
        foreach (var key in expected.ForeignKeys)
        {
            var existing = Find(actual.ForeignKeys, key.Name, item => item.Name);
            if (existing is null)
            {
                yield return AtStepZero(name, $"the new foreign key \"{key.Name}\"", Write(writer => key.WriteAddStatement(expected, writer)));
            }
            else if (!key.Equals(existing))
            {
                yield return SkippedChange(name, $"the foreign key \"{key.Name}\" changed");
            }
        }

        foreach (var extra in Extras(actual.ForeignKeys, expected.ForeignKeys, item => item.Name))
        {
            yield return SkippedOther(name, $"the foreign key \"{extra.Name}\" is not in the model: it stays");
        }
    }

    // As Weasel: only the checks the model names are compared; another check in the database is not seen.
    private static IEnumerable<SchemaChange> Checks(string name, Table expected, Table actual)
    {
        foreach (var check in expected.CheckConstraints)
        {
            var existing = Find(actual.CheckConstraints, check.Name, item => item.Name);
            if (existing is null)
            {
                yield return AtStepZero(name, $"the new check \"{check.Name}\"", CheckSql(expected, check));
            }
            else if (!check.Matches(existing))
            {
                yield return SkippedChange(name, $"the check \"{check.Name}\" changed");
            }
        }
    }

    // As Weasel's own delta writes a missing check (TableDelta.writeCheckConstraintUpdates): its declaration is internal.
    private static string CheckSql(Table table, TableCheckConstraint check) =>
        $"alter table {table.Identifier} add CONSTRAINT {SchemaUtils.QuoteName(check.Name, SchemaUtils.IdentifierUsage.General)} CHECK ({check.Expression});";

    // A changed function is replaced at step 0: Weasel's replacement drops it, and the old revision still calls it.
    private static SchemaChange Function(FunctionDelta delta, Migrator migrator)
    {
        var name = NameOf(delta.Expected);
        if (delta.Expected.IsRemoved)
        {
            return SkippedOther(name, "a removal the model declares: left for the declared drops");
        }

        return delta.Actual is null
            ? AtStart(name, "the new function", Write(writer => delta.Expected.WriteCreateStatement(migrator, writer)))
            : AtStepZero(name, "the function changed", Write(writer => delta.WriteUpdate(migrator, writer)));
    }

    private static SchemaChange OutsideTheTable(ISchemaObjectDelta delta) =>
        SkippedChange(
            NameOf(delta.SchemaObject),
            $"a {delta.SchemaObject.GetType().Name} ({delta.Difference}): outside the start's sorting table");

    private static T? Find<T>(IEnumerable<T> items, string name, Func<T, string> nameOf)
        where T : class =>
        items.FirstOrDefault(item => string.Equals(nameOf(item), name, StringComparison.OrdinalIgnoreCase));

    private static IEnumerable<T> Extras<T>(IEnumerable<T> actual, IEnumerable<T> expected, Func<T, string> nameOf)
    {
        var names = expected.Select(nameOf).ToHashSet(StringComparer.OrdinalIgnoreCase);
        return actual.Where(item => !names.Contains(nameOf(item)));
    }

    private static string NameOf(ISchemaObject schemaObject) => schemaObject.Identifier.QualifiedName;

    private static SchemaChange AtStart(string name, string what, string sql) =>
        new(SchemaChangeKind.AtStart, name, what, sql);

    private static SchemaChange AtStepZero(string name, string what, string sql) =>
        new(SchemaChangeKind.AtStepZero, name, what, sql);

    private static SchemaChange SkippedChange(string name, string what) => new(SchemaChangeKind.SkippedChange, name, what);

    private static SchemaChange SkippedOther(string name, string what) => new(SchemaChangeKind.SkippedOther, name, what);

    private static string Write(Action<TextWriter> write)
    {
        using var writer = new StringWriter(System.Globalization.CultureInfo.InvariantCulture);
        write(writer);
        return writer.ToString();
    }
}
