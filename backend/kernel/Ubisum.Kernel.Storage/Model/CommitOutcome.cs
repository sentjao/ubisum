using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// What a unit of work's one commit came to (Kernel spec 5.2 item 9, 4.3 step 7; the author, 19.12): returned by
/// <c>UnitOfWorkExecutor.ExecuteAsync</c>, never thrown. The set is closed: the constructor is private, so only the four
/// nested cases derive. The owner switches over them with a <c>default</c> that throws
/// <see cref="System.Diagnostics.UnreachableException"/>, as over an enum.
/// </summary>
public abstract record CommitOutcome
{
    private CommitOutcome()
    {
    }

    /// <summary>Marten's <c>SaveChangesAsync</c> returned: everything queued is in the database.</summary>
    public sealed record Committed : CommitOutcome;

    /// <summary>
    /// A stream's or a document's version had moved, or a table's row is not as it was read
    /// (<see cref="ITableWriter{TRow}"/>): rolled back. The owner reloads the state and calls <c>ExecuteAsync</c> again
    /// (guarantee 1).
    /// </summary>
    /// <param name="Exception">The conflict's exception, for the log or as the owner's inner exception.</param>
    public sealed record VersionConflict(Exception Exception) : CommitOutcome;

    /// <summary>
    /// The server refused the batch before it committed (a constraint, a serialization failure, a deadlock): rolled
    /// back, known. The owner decides by <see cref="Server"/>: a twin's processed <c>Id</c>, a stream's version, a
    /// failed drop set's constraint (4.3 step 7).
    /// </summary>
    /// <param name="Exception">The exception as thrown, for the log or as the owner's inner exception.</param>
    /// <param name="Server">The server's refusal, found in the chain of inner exceptions.</param>
    public sealed record Refused(Exception Exception, PostgresException Server) : CommitOutcome;

    /// <summary>
    /// Anything else (a broken connection, a time-out, the budget's cancellation, a failure before the batch or after
    /// Marten's <c>COMMIT</c>): never assumed rolled back. The input is retried with the same <c>Id</c>, and the
    /// processed table or a primary key tells (4.3 step 7).
    /// </summary>
    /// <param name="Exception">The exception as thrown.</param>
    public sealed record Unknown(Exception Exception) : CommitOutcome;
}
