using System.Diagnostics;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The heartbeat's decision (Kernel spec 4.11, the lease, item 2), a pure function (HLD 3.1, principle 12): the lease is
/// held only if the lease's own backend holds exactly the expected mode on the lease's key.
/// </summary>
public static class LeaseCheck
{
    /// <summary>Null when the lease is held as expected; otherwise what is wrong, for the log.</summary>
    public static string? FindProblem(LeaseMode expected, int leaseBackend, LeaseObservation seen)
    {
        var expectedMode = PgLocksMode(expected);
        if (seen.Backend != leaseBackend)
        {
            return $"the lease's connection reached backend {seen.Backend}, not its own {leaseBackend} (a pooler in between?)";
        }

        if (seen.Modes is [var only] && only == expectedMode)
        {
            return null;
        }

        return seen.Modes is []
            ? $"no lock on the lease's key, though the session lives (expected {expectedMode})"
            : $"holds {string.Join(" + ", seen.Modes)} on the lease's key, expected only {expectedMode}";
    }

    /// <summary>The mode as <c>pg_locks</c> names it.</summary>
    public static string PgLocksMode(LeaseMode mode) =>
        mode switch
        {
            LeaseMode.Exclusive => "ExclusiveLock",
            LeaseMode.Shared => "ShareLock",
            _ => throw new UnreachableException(),
        };
}
