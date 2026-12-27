namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// A capability's tables and queries as it declares them (Kernel spec 5.4): the definition made, the declarations
/// refused.
/// </summary>
public sealed class StorageMapTests
{
    private readonly StorageMap _map = new();

    [Fact]
    public void The_key_columns_are_one_composite_key_in_the_order_declared()
    {
        _map.Table<RangeRow>("ranges", t => t
            .KeyColumn("device_id", row => row.DeviceId)
            .Column("last_seq", row => row.LastSeq)
            .KeyColumn("first_seq", row => row.FirstSeq));

        var table = Assert.Single(_map.Tables).DefinitionIn("public");

        Assert.Equal("public.ranges", table.Identifier.QualifiedName);
        Assert.Equal(["device_id", "first_seq"], table.PrimaryKeyColumns);
        Assert.Equal("pkey_ranges", table.PrimaryKeyName);
    }

    [Fact]
    public void Only_a_NullableColumn_may_be_null()
    {
        TablesDatabase.DeclareStorage(_map);

        var nullable = _map.Tables[1].DefinitionIn("public").Columns
            .Where(column => column.AllowNulls && !column.IsPrimaryKey)
            .Select(column => column.Name);

        Assert.Equal(["note", "tries"], nullable);
    }

    [Theory]
    [InlineData("kernel_ranges", "the prefix kernel_ is the Kernel's own")]
    [InlineData("Ranges", "declared twice")]
    public void A_table_s_name_that_is_the_Kernel_s_or_taken_is_refused(string name, string reason)
    {
        _map.Table<RangeRow>("ranges", t => t.KeyColumn("device_id", row => row.DeviceId));

        var refused = Assert.Throws<ArgumentException>(
            () => _map.Table<Note>(name, t => t.KeyColumn("id", row => row.Id)));

        Assert.Contains(reason, refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void A_table_without_a_key_is_refused()
    {
        var refused = Assert.Throws<ArgumentException>(
            () => _map.Table<Note>("notes", t => t.Column("text", row => row.Text)));

        Assert.Contains("The table notes has no KeyColumn", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void A_column_declared_twice_is_refused()
    {
        var refused = Assert.Throws<ArgumentException>(
            () => _map.Table<Note>("notes", t => t
                .KeyColumn("id", row => row.Id)
                .Column("ID", row => row.Text)));

        Assert.Contains("The column ID is declared twice", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void Two_row_types_may_each_have_a_query_of_one_name()
    {
        _map.Query<RangeRow>("by-id", "select 1");
        _map.Query<Note>("by-id", "select 2");

        Assert.Equal("select 1", _map.Queries.SqlOf<RangeRow>("by-id"));
        Assert.Equal("select 2", _map.Queries.SqlOf<Note>("by-id"));
    }

    [Fact]
    public void A_query_declared_twice_for_one_row_type_is_refused()
    {
        _map.Query<Note>("by-id", "select 1");

        var refused = Assert.Throws<ArgumentException>(() => _map.Query<Note>("by-id", "select 2"));

        Assert.Contains("The query by-id of Note is declared twice", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void A_query_not_declared_for_the_row_type_is_refused()
    {
        _map.Query<Note>("by-id", "select 1");

        var refused = Assert.Throws<InvalidOperationException>(() => _map.Queries.SqlOf<RangeRow>("by-id"));

        Assert.Contains("There is no query by-id of RangeRow", refused.Message, StringComparison.Ordinal);
    }

    /// <summary>Dapper would leave a property without a column at its default and say nothing.</summary>
    [Fact]
    public void A_row_that_is_not_a_positional_record_is_refused()
    {
        var refused = Assert.Throws<ArgumentException>(() => _map.Query<RowOfProperties>("by-id", "select 1"));

        Assert.Contains("RowOfProperties has a parameterless constructor", refused.Message, StringComparison.Ordinal);
    }

    private sealed record RowOfProperties
    {
        public Guid Id { get; init; }
    }
}
