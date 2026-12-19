using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The host's log lines, source-generated (Kernel spec 8.1 item 2), as the lease's <c>LeaseLog</c> (4100–4199) and
/// Storage's <c>StorageLog</c> (4200–4299): each event its own method and <c>EventId</c> in 4300–4399 — 4300s the start
/// step, 4310s the lease's task. A method's name ends with its level. Each line names its capability: the lease's own
/// lines do not.
/// </summary>
internal static partial class HostingLog
{
    /// <summary>A revision created outside our Bicep: refused before anything is registered anywhere.</summary>
    [LoggerMessage(EventId = 4300, Level = LogLevel.Critical,
        Message = "The start is refused: {Refusal}")]
    public static partial void ForeignRevisionCritical(this ILogger log, string refusal);

    /// <summary>
    /// The start step of a capability failed — the start refused, or a failure no retry of the lease's connection
    /// cures: the host does not start, and never becomes ready.
    /// </summary>
    [LoggerMessage(EventId = 4301, Level = LogLevel.Critical,
        Message = "The start step of {Capability} failed; the host does not start")]
    public static partial void StartStepFailedCritical(this ILogger log, string capability, Exception failure);

    /// <summary>The start step of a capability done: its lease's connection open, its generation registered.</summary>
    [LoggerMessage(EventId = 4302, Level = LogLevel.Information,
        Message = "{Capability}: the generation {Stamp} registered (revision {Revision}, version {AppVersion}); " +
                  "its lease runs once the host has started")]
    public static partial void GenerationRegisteredInfo(
        this ILogger log,
        string capability,
        GenerationStamp stamp,
        string revision,
        string appVersion);

    /// <summary>The lease lost: the lease's own line said what was seen, at Error; this one the host's stop.</summary>
    [LoggerMessage(EventId = 4310, Level = LogLevel.Information,
        Message = "The lease of {Capability} is lost; the host stops with exit code {ExitCode}")]
    public static partial void LeaseLostStopsTheHostInfo(this ILogger log, string capability, int exitCode);

    /// <summary>Any other end of a lease's task: a failed post-lease step, a bug.</summary>
    [LoggerMessage(EventId = 4311, Level = LogLevel.Critical,
        Message = "The lease's task of {Capability} failed; the host stops with exit code {ExitCode}")]
    public static partial void LeaseTaskFailedCritical(
        this ILogger log,
        string capability,
        int exitCode,
        Exception failure);
}
