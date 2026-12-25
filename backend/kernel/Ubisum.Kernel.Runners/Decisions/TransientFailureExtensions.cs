using Npgsql;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// Whether a failure met before the commit is worth sending the same input again (Kernel spec 9.3 item 1; the author,
/// 23.12 and 24.12); pure. Asked inside the grain, while the exception is still whole: between two silos it loses its
/// class's properties, the SQLSTATE among them, so past the runner a transient failure is told only by its type,
/// <see cref="TransientHandlingException"/>.
/// </summary>
internal static class TransientFailureExtensions
{
    /// <summary>
    /// The server's own limits on the runtime role (5.10), which Npgsql does not call transient: a statement's time-out
    /// (<c>57014</c>), a transaction left idle (<c>25P03</c>), a transaction's time-out (<c>25P04</c>).
    /// </summary>
    private static readonly string[] _serverLimits = [PostgresErrorCodes.QueryCanceled, "25P03", "25P04"];

    /// <summary>
    /// True for a transient failure of the database, the runner's only dependency today: by Npgsql's own classification
    /// or one of the server's limits, bare or inside Marten's wrappers. A cancellation is not one, whatever is inside
    /// it: it is the budget's.
    /// </summary>
    /// <remarks>
    /// Not named <c>IsTransient</c>: beside Npgsql's property of that name both would compile, and for <c>57014</c> they
    /// answer differently.
    /// </remarks>
    public static bool IsTransientFailure(this Exception failure) =>
        failure switch
        {
            OperationCanceledException => false,
            NpgsqlException database => database.IsTransient || _serverLimits.Contains(database.SqlState),
            { InnerException: { } inner } => inner.IsTransientFailure(),
            _ => false,
        };

    /// <summary>The server's SQLSTATE, or null when the failure came without the server's answer: a lost connection.</summary>
    public static string? ServerSqlState(this Exception failure) =>
        failure switch
        {
            NpgsqlException database => database.SqlState,
            { InnerException: { } inner } => inner.ServerSqlState(),
            _ => null,
        };
}
