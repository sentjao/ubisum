using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The writer of a declared table: its SQL is made once, from the same definition the migration makes the table by, and
/// queued into the unit of work's session. Marten keeps the order of queued commands (9.64.1), so a delete and an insert
/// of one key in one commit run as called.
/// </summary>
internal sealed class TableWriter<TRow>(Table table, IReadOnlyList<TableColumn<TRow>> columns) : ITableWriter<TRow>
{
    private readonly string _insert = RowSql.InsertInto(table);

    private readonly string _delete = RowSql.DeleteFrom(table);

    public void Insert(UnitOfWork unitOfWork, TRow row) =>
        Queue(unitOfWork, _insert, row);

    public void Delete(UnitOfWork unitOfWork, TRow row) =>
        Queue(unitOfWork, _delete, row);

    private void Queue(UnitOfWork unitOfWork, string sql, TRow row)
    {
        ArgumentNullException.ThrowIfNull(unitOfWork);
        ArgumentNullException.ThrowIfNull(row);
        var values = columns.Select(column => column.ValueIn(row) ?? DBNull.Value);
        unitOfWork.Session.QueueSqlCommand(sql, [.. values]);
    }
}
