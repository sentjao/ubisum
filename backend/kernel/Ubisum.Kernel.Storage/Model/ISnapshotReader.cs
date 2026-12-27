namespace Ubisum.Kernel.Storage;

/// <summary>
/// Reads table rows in the runner's snapshot (Kernel spec 5.3; the author, 27.12), so the rows a decision is made on
/// and its stream's events are of one moment. The runner gives it to the capability's load class, which has no other
/// way to the database.
/// </summary>
public interface ISnapshotReader
{
    /// <summary>The rows of a named query, in the order its SQL gives them.</summary>
    /// <typeparam name="TRow">The row the query is declared for.</typeparam>
    /// <param name="query">The query's name and its parameters.</param>
    /// <param name="cancellationToken">The input's handling budget.</param>
    /// <exception cref="InvalidOperationException">
    /// The capability's storage map declares no such query, or its columns are not the row's.
    /// </exception>
    Task<IReadOnlyList<TRow>> ReadAsync<TRow>(RowQuery query, CancellationToken cancellationToken);
}
