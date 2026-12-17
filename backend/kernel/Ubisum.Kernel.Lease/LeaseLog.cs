using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The lease's log lines, source-generated (Kernel spec 4.11, "The lease's log"; 8.1 item 2; the author, 15.12): each
/// event its own method and <c>EventId</c> in 4100–4199 — 4100s the session, 4120s the heartbeat, 4140s the candidate
/// loop, 4160s the opening, 4180s the activation. A method's name ends with its level (8.1; the author, 17.12).
/// </summary>
internal static partial class LeaseLog
{
    /// <summary>A bug, reported and not thrown: a throw from a disposal would replace the exception being handled.</summary>
    [LoggerMessage(EventId = 4101, Level = LogLevel.Error,
        Message = "BUG: released the {Mode} lock on the lease's key, but this session held none")]
    public static partial void ReleaseFoundNoLockError(this ILogger log, LeaseMode mode);

    /// <summary>The release's call failed, and the session ended with it: the server freed the lock.</summary>
    [LoggerMessage(EventId = 4102, Level = LogLevel.Debug,
        Message = "The release of the {Mode} lock failed; the lease's session ended with it")]
    public static partial void ReleaseFailedDebug(this ILogger log, LeaseMode mode, Exception failure);

    /// <summary>The connection is given up either way: a socket that fails to close is a broken one.</summary>
    [LoggerMessage(EventId = 4103, Level = LogLevel.Debug,
        Message = "The lease's connection did not close cleanly")]
    public static partial void ConnectionDidNotCloseDebug(this ILogger log, Exception failure);

    /// <summary>A check found the lease held as expected: every 2 s, so only at <c>Trace</c>.</summary>
    [LoggerMessage(EventId = 4120, Level = LogLevel.Trace,
        Message = "Heartbeat: the {Mode} lock on the lease's key held by backend {Backend}")]
    public static partial void HeartbeatHeldTrace(this ILogger log, LeaseMode mode, int backend);

    /// <summary>The lease is lost: what the heartbeat saw, and the failed call's exception if that was it.</summary>
    [LoggerMessage(EventId = 4121, Level = LogLevel.Error,
        Message = "The lease is lost: {Problem}; the lease's session ends")]
    public static partial void LeaseLostError(this ILogger log, string problem, Exception? failure);

    /// <summary>The reaper ended a silent holder's session: never seen in a calm system (4.11, the reaper, item 7).</summary>
    [LoggerMessage(EventId = 4140, Level = LogLevel.Warning,
        Message = "The reaper ended {ApplicationName}'s backend {Pid}, silent for longer than {Silence}: {Outcome}")]
    public static partial void TerminatedSilentHolderWarn(
        this ILogger log,
        string applicationName,
        int pid,
        TimeSpan silence,
        string outcome);

    /// <summary>The exclusive lock kept: the replica leads the activation.</summary>
    [LoggerMessage(EventId = 4141, Level = LogLevel.Information,
        Message = "The lease: leader ({Action}); the current generation was {Current}")]
    public static partial void LeadsInfo(this ILogger log, ExclusiveRoundAction action, string current);

    /// <summary>The exclusive lock switched to shared: its own generation Active, no other holder.</summary>
    [LoggerMessage(EventId = 4142, Level = LogLevel.Information,
        Message = "The lease: admitted by the winner's switch; its own generation {Stamp} is Active")]
    public static partial void AdmittedByTheSwitchInfo(this ILogger log, GenerationStamp stamp);

    /// <summary>The shared lock kept: its own generation Active.</summary>
    [LoggerMessage(EventId = 4143, Level = LogLevel.Information,
        Message = "The lease: admitted by the shared try; its own generation {Stamp} is Active")]
    public static partial void AdmittedByTheSharedTryInfo(this ILogger log, GenerationStamp stamp);

    /// <summary>A newer generation is current: the replica holds nothing and waits to be stopped.</summary>
    [LoggerMessage(EventId = 4144, Level = LogLevel.Information,
        Message = "The lease: stale; the current generation is {Current}; holds nothing, waits to be stopped")]
    public static partial void StaleInfo(this ILogger log, string current);

    /// <summary>The next round: logged once per change of what the replica sees, not every round.</summary>
    [LoggerMessage(EventId = 4145, Level = LogLevel.Debug,
        Message = "The lease: waiting; {Seen}")]
    public static partial void WaitsDebug(this ILogger log, string seen);

    /// <summary>
    /// A refusal worth another attempt, with its exception whole (the author, 17.12): logged once per change of the
    /// failure, not every attempt.
    /// </summary>
    [LoggerMessage(EventId = 4160, Level = LogLevel.Warning,
        Message = "The lease: attempt {Attempt}, its connection could not be opened; retried every 1 s ± 25 %, " +
                  "never fatal")]
    public static partial void LeaseConnectionRefusedWarn(this ILogger log, int attempt, Exception failed);

    /// <summary>The connection opened after a refusal; an opening at the first attempt is not logged.</summary>
    [LoggerMessage(EventId = 4161, Level = LogLevel.Information,
        Message = "The lease: its connection opened at attempt {Attempt}")]
    public static partial void LeaseConnectionOpenedInfo(this ILogger log, int attempt);

    /// <summary>The leader's first write: its own generation Activating, the older current one Superseded.</summary>
    [LoggerMessage(EventId = 4180, Level = LogLevel.Information,
        Message = "The lease: recorded Activating for {Stamp} (the older current generation, if any, Superseded); " +
                  "the post-lease steps begin")]
    public static partial void RecordedActivatingInfo(this ILogger log, GenerationStamp stamp);

    /// <summary>Every post-lease step done: Active, and the winner's switch.</summary>
    [LoggerMessage(EventId = 4181, Level = LogLevel.Information,
        Message = "The lease: recorded Active for {Stamp}; the winner's switch done, admitted with the shared lock")]
    public static partial void RecordedActiveInfo(this ILogger log, GenerationStamp stamp);
}
