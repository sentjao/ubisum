using JasperFx;
using JasperFx.Events;
using Npgsql;
using MartenStreamCollision = Marten.Exceptions.ExistingStreamIdCollisionException;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The commit's outcome from what Marten's <c>SaveChangesAsync</c> threw (Kernel spec 4.3 step 7; the author, 19.12):
/// a pure function. The known list is explicit and narrow, and everything else is unknown, so every miss errs to the
/// safe side — a commit taken for unknown is retried with the same <c>Id</c> and found a duplicate, while a commit
/// taken for rolled back could be decided again.
/// </summary>
internal static class CommitClassification
{
    /// <summary>
    /// SQLSTATE <c>40001</c> (serialization) and <c>40P01</c> (deadlock), by code: class 40 is never matched whole,
    /// since <c>40003</c> ("statement completion unknown") is unknown.
    /// </summary>
    private static readonly string[] _rolledBackClass40 =
    [
        PostgresErrorCodes.SerializationFailure,
        PostgresErrorCodes.DeadlockDetected,
    ];

    public static CommitOutcome Of(Exception exception)
    {
        ArgumentNullException.ThrowIfNull(exception);
        if (IsVersionConflict(exception))
        {
            return new CommitOutcome.VersionConflict(exception);
        }

        var refusal = FindRefusal(exception);
        if (refusal is not null)
        {
            return new CommitOutcome.Refused(exception, refusal);
        }

        return new CommitOutcome.Unknown(exception);
    }

    /// <summary>
    /// Marten's native conflict types, as thrown by Marten 9.64.1; the list grows as a type is met (the author, 27.11):
    /// <list type="bullet">
    /// <item>a document's or a stream's version had moved: <see cref="ConcurrencyException"/>, which
    /// <see cref="EventStreamUnexpectedMaxEventIdException"/> derives from; the Kernel's own <see cref="RowOperation"/>
    /// gives it too, for a table's row that is not as it was read;</item>
    /// <item>a stream started twice: Marten's own <see cref="MartenStreamCollision"/>, and JasperFx's, which the stores
    /// move to;</item>
    /// <item>a document inserted twice, found by Marten itself — its insert does nothing on a taken <c>Id</c>, and
    /// Marten rolls back when no row comes back — so without the server's exception inside; with one inside (a unique
    /// index of the owner's), it is the server's refusal.</item>
    /// </list>
    /// Several conflicts of one batch come as an <see cref="AggregateException"/>, rolled back as one.
    /// </summary>
    private static bool IsVersionConflict(Exception exception) =>
        exception switch
        {
            ConcurrencyException => true,
            MartenStreamCollision => true,
            ExistingStreamIdCollisionException => true,
            DocumentAlreadyExistsException { InnerException: null } => true,
            AggregateException aggregate => aggregate.InnerExceptions.Count > 0
                                            && aggregate.InnerExceptions.All(IsVersionConflict),
            _ => false,
        };

    /// <summary>
    /// The server's refusal before the commit: a <see cref="PostgresException"/>, directly or inside Marten's wrappers,
    /// of class <c>23</c> (a deferred constraint at <c>COMMIT</c> included), <c>40001</c> or <c>40P01</c>.
    /// </summary>
    private static PostgresException? FindRefusal(Exception? exception) =>
        exception switch
        {
            null => null,
            PostgresException server when IsRolledBack(server.SqlState) => server,
            PostgresException => null,
            _ => FindRefusal(exception.InnerException),
        };

    private static bool IsRolledBack(string sqlState) =>
        sqlState.StartsWith("23", StringComparison.Ordinal) || _rolledBackClass40.Contains(sqlState);
}
