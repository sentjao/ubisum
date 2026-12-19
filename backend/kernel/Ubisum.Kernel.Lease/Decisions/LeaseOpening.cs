using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// Opening the lease's connection at start (Kernel spec 4.11, the lease, items 2 and 6: "Opening it at start is
/// retried, never fatal"; 5.9: a "too many clients" in a deployment's overlap) — its settings, what is worth another
/// attempt, and the pause before it. Pure.
/// </summary>
public static class LeaseOpening
{
    /// <summary>
    /// The pause between attempts, before Polly's jitter of ± 25 %: 750 to 1250 ms, drawn anew each time — after a
    /// failover every Core process restarts at once, and attempts in step would aggravate a "too many clients" instead
    /// of curing it (the author, 16.12 and 17.12).
    /// </summary>
    public static readonly TimeSpan Pause = TimeSpan.FromSeconds(1);

    /// <summary>
    /// Npgsql gives up on a server that stops answering only after the command's time-out plus twice this (spike 57:
    /// 32 s by default, 6 s with 2 s), so a silent server is noticed within about 8 s.
    /// </summary>
    public static readonly TimeSpan ConnectTimeout = TimeSpan.FromSeconds(2);

    /// <summary>
    /// The configured string with the lease's own settings over it, whatever it says (4.11, the lease, item 2): not
    /// pooled, the process's identity as its <c>Application Name</c>, a connect time-out of 2 s, never enlisted in an
    /// ambient transaction. Direct (never through PgBouncer) and under the runtime role — the configuration's part.
    /// </summary>
    /// <param name="runtimeConnectionString">The capability's database, under its runtime role, direct.</param>
    /// <param name="identity">The process's identity, which the reaper compares.</param>
    public static string ConnectionStringOf(string runtimeConnectionString, ProcessIdentity identity) =>
        new NpgsqlConnectionStringBuilder(runtimeConnectionString)
        {
            Pooling = false,
            ApplicationName = identity.Value,
            Timeout = (int)ConnectTimeout.TotalSeconds,
            Enlist = false,
        }.ConnectionString;

    /// <summary>
    /// Npgsql's own classification, <see cref="NpgsqlException.IsTransient"/>: too many clients (53300), the server
    /// starting or shutting down (57P03), a failed or lost connection (class 08), a socket error or a time-out —
    /// retried. A wrong password (28P01), a role that may not log in (28000), a missing database (3D000) — a
    /// configuration error no retry cures: the start fails at once, visibly.
    /// </summary>
    public static bool ShouldRetry(Exception failed) => failed is NpgsqlException { IsTransient: true };

    /// <summary>
    /// A failure as one line — the server's SQLSTATE and text, or the client's exception — compared with the last
    /// one logged, so that a failure that lasts is one line, not one per attempt. The line itself carries the
    /// exception.
    /// </summary>
    public static string Describe(Exception failed) =>
        failed switch
        {
            PostgresException server => $"{server.SqlState}: {server.MessageText}",
            _ => $"{failed.GetType().Name}: {failed.Message}",
        };
}
