using System.Diagnostics;

namespace Ubisum.Spike.Lease;

/// <summary>The lock a replica holds on the lease's key: exclusive while it activates, shared once admitted.</summary>
public enum LeaseMode
{
    Exclusive,
    Shared,
}

/// <summary>
/// One look at pg_locks from the lease's connection: the backend the connection reached and the modes that backend
/// holds on the lease's key.
/// </summary>
public sealed record LeaseObservation(int Backend, IReadOnlyList<string> Modes);

/// <summary>
/// The heartbeat's decision (Kernel spec 4.11, the lease, item 2) - a pure function, unit-tested (HLD 3.1,
/// principle 12): the lease is held only if the lease's own backend holds exactly the expected mode on its key.
/// </summary>
public static class LeaseCheck
{
    /// <summary>Null when the lease is held as expected; otherwise what is wrong.</summary>
    public static string? FindProblem(LeaseMode expected, int leaseBackend, LeaseObservation seen)
    {
        var expectedMode = PgLocksMode(expected);
        return seen switch
        {
            _ when seen.Backend != leaseBackend =>
                $"the lease's connection reached backend {seen.Backend}, not its own {leaseBackend} (a pooler in between?)",
            { Modes: [] } =>
                $"no lock on key {LeaseSession.LeaseKey}, though the session lives",
            { Modes: [var only] } when only == expectedMode =>
                null,
            _ =>
                $"holds {string.Join(" + ", seen.Modes)} on key {LeaseSession.LeaseKey}, expected only {expectedMode}",
        };
    }

    /// <summary>The mode as pg_locks names it.</summary>
    public static string PgLocksMode(LeaseMode mode) =>
        mode switch
        {
            LeaseMode.Exclusive => "ExclusiveLock",
            LeaseMode.Shared => "ShareLock",
            _ => throw new UnreachableException(),
        };
}
