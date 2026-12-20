using Npgsql;

namespace Ubisum.Kernel.Hosting;

/// <summary>What the start does when its wait for the migration lock ends by an error.</summary>
internal enum MigrationLockWaitAction
{
    /// <summary>The DDL role's <c>lock_timeout</c> ran out: another start holds the lock; wait again after 1 s.</summary>
    Retry,

    /// <summary>Anything else: the start fails.</summary>
    Fail,
}

/// <summary>
/// The wait for the migration lock (Kernel spec 11.1; row 1.12b, point 5a — the author's own variant, 20.12): the
/// blocking <c>pg_advisory_lock</c> queues within the DDL role's <c>lock_timeout</c> (5 s, 5.10), which bounds advisory
/// locks too; its end, <c>55P03</c>, is not a failure — the start writes an <c>Information</c> line and queues again
/// after 1 s, until it has the lock or the host stops. Never a failed start. Pure.
/// </summary>
internal static class MigrationLockWait
{
    /// <summary>PostgreSQL's <c>lock_not_available</c>: "canceling statement due to lock timeout".</summary>
    public const string LockNotAvailable = "55P03";

    /// <summary>The pause before the next wait in the queue.</summary>
    public static readonly TimeSpan RetryAfter = TimeSpan.FromSeconds(1);

    public static MigrationLockWaitAction Decide(Exception failure) =>
        failure is PostgresException { SqlState: LockNotAvailable }
            ? MigrationLockWaitAction.Retry
            : MigrationLockWaitAction.Fail;
}
