using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The writer of a declared table: its SQL is made once, from the same definition the migration makes the table by, and
/// each write is queued into the unit of work's session as a <see cref="RowOperation"/>.
/// </summary>
internal sealed class TableWriter<TRow>(Table table, IReadOnlyList<TableColumn<TRow>> columns) : ITableWriter<TRow>
{
    private readonly string _insert = RowSql.Insert(table);

    private readonly string _update = RowSql.Update(table);

    private readonly string _delete = RowSql.Delete(table);

    public void Insert(UnitOfWork unitOfWork, TRow row) =>
        Queue(unitOfWork, _insert, ValuesOf(row));

    public void Update(UnitOfWork unitOfWork, TRow read, TRow changed) =>
        Queue(unitOfWork, _update, [.. ValuesOf(changed), .. ValuesOf(read)]);

    public void Delete(UnitOfWork unitOfWork, TRow read) =>
        Queue(unitOfWork, _delete, ValuesOf(read));

    private void Queue(UnitOfWork unitOfWork, string sql, IReadOnlyList<ColumnValue> values)
    {
        ArgumentNullException.ThrowIfNull(unitOfWork);
        unitOfWork.Session.QueueOperation(new RowOperation(table.Identifier.QualifiedName, sql, values));
    }

    /// <summary>The row's values, in the order the columns are declared, as <see cref="RowSql"/> expects them.</summary>
    private List<ColumnValue> ValuesOf(TRow row)
    {
        ArgumentNullException.ThrowIfNull(row);
        return columns
            .Select(column => new ColumnValue(column.Type.Parameter, column.ValueIn(row)))
            .ToList();
    }
}
