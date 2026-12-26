namespace Ubisum.Kernel.Storage;

/// <summary>
/// Writes the rows of one table of the storage map (Kernel spec 5.1; the author, 26.12). It only queues: nothing
/// reaches the database before the unit of work's one commit (5.2), and the writes run in the order called. An update
/// or a delete is of the row <b>as it was read</b>: one that another process has changed or deleted since makes the
/// commit a <see cref="CommitOutcome.VersionConflict"/>, so the owner reloads and decides again. Given to the runner
/// and the Kernel's jobs, never to capability code (5.12 item 9).
/// </summary>
/// <typeparam name="TRow">The table's row, declared by <see cref="StorageMap.Table{TRow}"/>.</typeparam>
public interface ITableWriter<TRow>
{
    /// <summary>
    /// Queues a new row. A taken key makes the whole commit <see cref="CommitOutcome.Refused"/>, also when an update or a
    /// delete in it meets a conflict: the server's refusal comes first.
    /// </summary>
    /// <param name="unitOfWork">The unit of work of the table's own capability.</param>
    /// <param name="row">The new row.</param>
    void Insert(UnitOfWork unitOfWork, TRow row);

    /// <summary>Queues the change of a row; its key may change too.</summary>
    /// <param name="unitOfWork">The unit of work of the table's own capability.</param>
    /// <param name="read">The row as read: all its columns are compared.</param>
    /// <param name="changed">The row to put in its place.</param>
    void Update(UnitOfWork unitOfWork, TRow read, TRow changed);

    /// <summary>Queues the delete of a row.</summary>
    /// <param name="unitOfWork">The unit of work of the table's own capability.</param>
    /// <param name="read">The row as read: all its columns are compared.</param>
    void Delete(UnitOfWork unitOfWork, TRow read);
}
