using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The host's log lines, source-generated (Kernel spec 8.1 item 2), as the lease's <c>LeaseLog</c> (4100–4199) and
/// Storage's <c>StorageLog</c> (4200–4299): each event its own method and <c>EventId</c> in 4300–4399 — 4300s the start
/// step, 4310s the lease's task, 4320s the start's migration, 4330s post-lease step 0. A method's name ends with its level. Each line names its capability: the lease's own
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

    /// <summary>The start's migration applied its changes in one transaction (11.1; plan row 1.12b).</summary>
    [LoggerMessage(EventId = 4320, Level = LogLevel.Information,
        Message = "{Capability}: migrated: {Count} changes")]
    public static partial void MigratedInfo(this ILogger log, string capability, int count);

    /// <summary>The start's migration found nothing to apply at start (only the default privileges, set again).</summary>
    [LoggerMessage(EventId = 4321, Level = LogLevel.Information,
        Message = "{Capability}: migrated: no changes")]
    public static partial void NoChangesInfo(this ILogger log, string capability);

    /// <summary>
    /// Another start holds the migration lock: the DDL role's <c>lock_timeout</c> ended the wait; it queues again
    /// (row 1.12b, point 5a). Never a failure.
    /// </summary>
    [LoggerMessage(EventId = 4322, Level = LogLevel.Information,
        Message = "{Capability}: waiting for the migration lock, which another start holds; queued again in {Seconds} s")]
    public static partial void WaitingForMigrationLockInfo(this ILogger log, string capability, double seconds);

    /// <summary>A restricting change, left for post-lease step 0 (plan row 1.12c).</summary>
    [LoggerMessage(EventId = 4323, Level = LogLevel.Information,
        Message = "{Capability}: {Object}: {What}: left for post-lease step 0")]
    public static partial void ChangeLeftForStepZeroInfo(this ILogger log, string capability, string @object, string what);

    /// <summary>A change of an existing item, skipped: a change is a drop and an add, so ours go under a new name.</summary>
    [LoggerMessage(EventId = 4324, Level = LogLevel.Warning,
        Message = "{Capability}: {Object}: {What}: skipped; a change goes under a new name (Kernel spec 11.1)")]
    public static partial void ChangeSkippedWarning(this ILogger log, string capability, string @object, string what);

    /// <summary>An extra in the database, a declared removal, storage or partitions: skipped (11.2, only explicit drops).</summary>
    [LoggerMessage(EventId = 4325, Level = LogLevel.Information,
        Message = "{Capability}: {Object}: {What}: skipped")]
    public static partial void DifferenceSkippedInfo(this ILogger log, string capability, string @object, string what);

    /// <summary>One change a migration applied — at start or in step 0 — after its commit.</summary>
    [LoggerMessage(EventId = 4326, Level = LogLevel.Debug,
        Message = "{Capability}: {Object}: {What}: applied")]
    public static partial void ChangeAppliedDebug(this ILogger log, string capability, string @object, string what);

    /// <summary>Post-lease step 0 applied its changes in one transaction (4.11, the handover, step 5; plan row 1.12c).</summary>
    [LoggerMessage(EventId = 4330, Level = LogLevel.Information,
        Message = "{Capability}: step 0: {Count} changes")]
    public static partial void StepZeroAppliedInfo(this ILogger log, string capability, int count);

    /// <summary>Post-lease step 0 found nothing to apply (only the default privileges, set again).</summary>
    [LoggerMessage(EventId = 4331, Level = LogLevel.Information,
        Message = "{Capability}: step 0: no changes")]
    public static partial void StepZeroNoChangesInfo(this ILogger log, string capability);

    /// <summary>A transient failure of step 0: the whole step runs again after the pause (row 1.12c, point 3).</summary>
    [LoggerMessage(EventId = 4332, Level = LogLevel.Warning,
        Message = "{Capability}: step 0 failed ({Failure}); retry {Attempt} of {Retries} in {Seconds} s")]
    public static partial void StepZeroRetryWarning(
        this ILogger log,
        string capability,
        string failure,
        int attempt,
        int retries,
        double seconds,
        Exception exception);
}
