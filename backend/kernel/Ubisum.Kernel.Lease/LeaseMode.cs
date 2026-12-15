namespace Ubisum.Kernel.Lease;

/// <summary>The lock a replica holds on the lease's key: exclusive while it activates, shared once admitted (4.11).</summary>
public enum LeaseMode
{
    Exclusive = 1,
    Shared = 2,
}

/// <summary>One session the reaper ended, or found gone, or could not see go within its wait (4.11, the reaper).</summary>
public sealed record ReapedSession(string ApplicationName, int Pid, string Outcome);

/// <summary>
/// One look at <c>pg_locks</c> from the lease's connection: the backend the connection reached and the modes that
/// backend holds on the lease's key, as <c>pg_locks</c> names them.
/// </summary>
public sealed record LeaseObservation(int Backend, IReadOnlyList<string> Modes);
