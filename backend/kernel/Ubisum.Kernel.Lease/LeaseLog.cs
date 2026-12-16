using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The lease's log lines, source-generated (Kernel spec 4.11, "The lease's log"; 8.1 item 2; the author, 15.12): each
/// event its own method and <c>EventId</c> in 4100–4199 — 4100s the session, 4120s the heartbeat, 4140s the candidate
/// loop, 4160s the opening.
/// </summary>
internal static partial class LeaseLog
{
    /// <summary>A bug, reported and not thrown: a throw from a disposal would replace the exception being handled.</summary>
    [LoggerMessage(EventId = 4101, Level = LogLevel.Error,
        Message = "BUG: released the {Mode} lock on the lease's key, but this session held none")]
    public static partial void ReleaseFoundNoLock(this ILogger log, LeaseMode mode);

    /// <summary>The release's call failed, and the session ended with it: the server freed the lock.</summary>
    [LoggerMessage(EventId = 4102, Level = LogLevel.Debug,
        Message = "The release of the {Mode} lock failed; the lease's session ended with it")]
    public static partial void ReleaseFailed(this ILogger log, LeaseMode mode, Exception failure);

    /// <summary>The connection is given up either way: a socket that fails to close is a broken one.</summary>
    [LoggerMessage(EventId = 4103, Level = LogLevel.Debug,
        Message = "The lease's connection did not close cleanly")]
    public static partial void ConnectionDidNotClose(this ILogger log, Exception failure);

    /// <summary>A check found the lease held as expected: every 2 s, so only at <c>Trace</c>.</summary>
    [LoggerMessage(EventId = 4120, Level = LogLevel.Trace,
        Message = "Heartbeat: the {Mode} lock on the lease's key held by backend {Backend}")]
    public static partial void HeartbeatHeld(this ILogger log, LeaseMode mode, int backend);

    /// <summary>The lease is lost: what the heartbeat saw, and the failed call's exception if that was it.</summary>
    [LoggerMessage(EventId = 4121, Level = LogLevel.Error,
        Message = "The lease is lost: {Problem}; the lease's session ends")]
    public static partial void LeaseLost(this ILogger log, string problem, Exception? failure);
}
