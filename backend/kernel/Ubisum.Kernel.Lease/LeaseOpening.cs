using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// Opening the lease's connection at start (Kernel spec 4.11, the lease, item 6: "Opening it at start is retried, never
/// fatal"; 5.9: a "too many clients" in a deployment's overlap) — what is worth another attempt, and the pause before
/// it. Pure.
/// </summary>
public static class LeaseOpening
{
    /// <summary>The pause between attempts, before its jitter (the author, 16.12).</summary>
    public static readonly TimeSpan Pause = TimeSpan.FromSeconds(1);

    /// <summary>
    /// The jitter's upper bound, included: a pause is 1000 to 1250 ms, drawn anew each time — after a failover every
    /// Core process restarts at once, and attempts in step would aggravate a "too many clients" instead of curing it.
    /// </summary>
    public const int JitterMillisecondsMax = 250;

    /// <summary>
    /// Npgsql's own classification, <see cref="NpgsqlException.IsTransient"/>: too many clients (53300), the server
    /// starting or shutting down (57P03), a failed or lost connection (class 08), a socket error or a time-out —
    /// retried. A wrong password (28P01), a role that may not log in (28000), a missing database (3D000) — a
    /// configuration error no retry cures: the start fails at once, visibly.
    /// </summary>
    public static bool IsWorthRetrying(Exception failed) => failed is NpgsqlException { IsTransient: true };

    /// <summary>A failure as one line: the server's SQLSTATE and text, or the client's exception.</summary>
    public static string Describe(Exception failed) =>
        failed switch
        {
            PostgresException server => $"{server.SqlState}: {server.MessageText}",
            _ => $"{failed.GetType().Name}: {failed.Message}",
        };
}
