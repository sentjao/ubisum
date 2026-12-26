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
            """insert into public.ranges (device_id, "order", first_seq, note) values (?, ?, ?, ?) returning 1""",
            RowSql.Insert(_table));

    [Fact]
    public void The_update_sets_every_column_of_the_row_as_it_was_read() =>
        Assert.Equal(
            """update public.ranges set device_id = ?, "order" = ?, first_seq = ?, note = ? """ +
            """where device_id = ? and "order" = ? and first_seq = ? and note is not distinct from ? """ +
            "returning 1",
            RowSql.Update(_table));

    [Fact]
    public void The_delete_is_of_the_row_as_it_was_read() =>
        Assert.Equal(
            "delete from public.ranges " +
            """where device_id = ? and "order" = ? and first_seq = ? and note is not distinct from ? """ +
            "returning 1",
            RowSql.Delete(_table));
}
