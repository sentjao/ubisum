namespace Ubisum.Spike.Lease;

/// <summary>
/// What a replica reports: a line for the reader (<see cref="Note"/>) or a fact a scenario test waits for and
/// asserts. Every event also carries its line, so the console and a test's timeline read the same.
/// </summary>
public enum ReplicaEventKind
{
    /// <summary>A line for the reader only (a step's progress, a barrier).</summary>
    Note,

    /// <summary>
    /// The lease's connection could not be opened at start, for a reason worth another attempt - "too many clients" in
    /// a deployment's overlap (5.9). Reported once per different failure; the attempts go on.
    /// </summary>
    LeaseConnectionRefused,

    SessionOpened,
    Registered,
    StartRefused,

    /// <summary>The candidate loop: another generation is current; released, the next round.</summary>
    Waits,

    /// <summary>The candidate loop: both tries refused - a leader is activating.</summary>
    KeptOutByALeader,

    /// <summary>
    /// The reaper ended a session of a process that held the lease's key and fell silent (4.11, "The reaper",
    /// item 7) - at Warning in the Kernel: it never fires in a calm system. One report per session.
    /// </summary>
    TerminatedSilentHolder,

    /// <summary>The exclusive lock on an empty history: the first activation.</summary>
    LeadsTheFirstActivation,

    /// <summary>The exclusive lock with an older generation current: the takeover.</summary>
    LeadsTheTakeover,

    /// <summary>The exclusive lock with its own generation Activating: its leader is gone, the steps again.</summary>
    LeadsAgain,

    RecordedActivating,
    RecordedActive,

    /// <summary>Its own generation Active, read under the shared lock.</summary>
    AdmittedByTheSharedTry,

    /// <summary>A restarted replica of the Active generation that found no other holder: the winner's switch.</summary>
    AdmittedByTheExclusiveTry,

    Stale,
    GateOpened,
    HeartbeatHeld,
    LeaseLost,
    Stopped,
    Killed,

    /// <summary>
    /// A bug found and reported without a throw - a lock's handle released a lock its session did not hold
    /// (<see cref="LeaseLock"/>). Visible, never silent: a scenario with one fails.
    /// </summary>
    Bug,
}

/// <summary>One report of one replica, timed when it was made.</summary>
public sealed record ReplicaEvent(DateTimeOffset At, string Replica, ReplicaEventKind Kind, string Text);

/// <summary>
/// A replica's reports, sent to whoever runs it: the console prints them, a scenario test records them. Each report
/// is timed by <paramref name="time"/> (Kernel spec 3.1: no direct clock reads).
/// </summary>
public sealed class Journal(string replica, Action<ReplicaEvent> sink, TimeProvider time)
{
    public void Note(string text) => Report(ReplicaEventKind.Note, text);

    public void Report(ReplicaEventKind kind, string text) => sink(new ReplicaEvent(time.GetLocalNow(), replica, kind, text));

    /// <summary>The console's form of a report, the same as the spike printed before the runner.</summary>
    public static string Format(ReplicaEvent report) => $"{report.At:HH:mm:ss.fff} [{report.Replica}] {report.Text}";
}
