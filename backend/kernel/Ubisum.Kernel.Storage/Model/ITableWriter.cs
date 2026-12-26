namespace Ubisum.Kernel.Storage;

/// <summary>
/// Writes the rows of one table of the storage map (Kernel spec 5.1; the author, 26.12). It only queues: nothing
/// reaches the database before the unit of work's one commit (5.2). To change a row is to delete it and insert the new
/// one in one commit, in this order: of two processes that read the same row, the second one's delete no longer finds
/// it, its insert meets the first one's key, and its commit is refused. Given to the runner and the Kernel's jobs,
/// never to capability code (5.12 item 9).
/// </summary>
/// <typeparam name="TRow">The table's row, declared by <see cref="StorageMap.Table{TRow}"/>.</typeparam>
public interface ITableWriter<TRow>
{
    /// <summary>
    /// Queues the row's insert. A taken key makes the whole commit <see cref="CommitOutcome.Refused"/>.
    /// </summary>
    /// <param name="unitOfWork">The unit of work of the table's own capability.</param>
    /// <param name="row">The new row.</param>
    void Insert(UnitOfWork unitOfWork, TRow row);

    /// <summary>
    /// Queues the delete of the row as it was read: all its columns are compared, so a row another process has changed
    /// since stays. No such row is no error.
    /// </summary>
    /// <param name="unitOfWork">The unit of work of the table's own capability.</param>
    /// <param name="row">The row as read.</param>
    void Delete(UnitOfWork unitOfWork, TRow row);
}
