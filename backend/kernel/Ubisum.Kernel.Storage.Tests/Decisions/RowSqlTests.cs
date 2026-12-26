using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The SQL that writes one row, from the table's definition (Kernel spec 5.1).</summary>
public sealed class RowSqlTests
{
    private readonly Table _table = new("public.ranges");

    public RowSqlTests()
    {
        _table.AddColumn("device_id", "uuid").AsPrimaryKey();
        _table.AddColumn("order", "text").NotNull();
        _table.AddColumn("first_seq", "bigint").AsPrimaryKey();
        _table.AddColumn("note", "text");
    }

    [Fact]
    public void The_insert_names_every_column_in_the_order_declared() =>
        Assert.Equal(
            """insert into public.ranges (device_id, "order", first_seq, note) values (?, ?, ?, ?)""",
            RowSql.InsertInto(_table));

    [Fact]
    public void The_delete_compares_every_column_and_a_null_with_a_null() =>
        Assert.Equal(
            "delete from public.ranges " +
            """where device_id = ? and "order" = ? and first_seq = ? and note is not distinct from ?""",
            RowSql.DeleteFrom(_table));
}
