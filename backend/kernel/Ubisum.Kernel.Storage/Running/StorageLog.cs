using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The unit of work's log lines, source-generated (Kernel spec 5.2 item 11; 8.1 item 2; the author, 19.12): one per
/// commit outcome, each its own <c>EventId</c> in 4200–4299, with the capability, the place and two durations — the
/// whole unit of work and the commit (5.10 item 1). A method's name ends with its level (8.1). An exception from the
/// owner's work is not logged here (the owner's failure path logs it), nor the nesting (thrown, naming both).
/// </summary>
internal static partial class StorageLog
{
    /// <summary>One per input, so only at <c>Debug</c>: the runner's outcome line reports success.</summary>
    [LoggerMessage(EventId = 4200, Level = LogLevel.Debug,
        Message = "{Capability}: {Place} committed in {DurationMs} ms, the commit {CommitMs} ms")]
    public static partial void CommittedDebug(
        this ILogger log,
        string capability,
        string place,
        double durationMs,
        double commitMs);

    /// <summary>Ordinary concurrency: the owner reloads the state and calls <c>ExecuteAsync</c> again.</summary>
    [LoggerMessage(EventId = 4201, Level = LogLevel.Information,
        Message = "{Capability}: {Place} met a version conflict and was rolled back in {DurationMs} ms, "
                  + "the commit {CommitMs} ms")]
    public static partial void VersionConflictInfo(
        this ILogger log,
        string capability,
        string place,
        double durationMs,
        double commitMs,
        Exception conflict);

    /// <summary>The owner decides by it; an <c>Error</c> belongs to whoever knows a retry did not help.</summary>
    [LoggerMessage(EventId = 4202, Level = LogLevel.Warning,
        Message = "{Capability}: {Place} was refused by the server ({SqlState}, constraint {ConstraintName} "
                  + "on {TableName}) and rolled back in {DurationMs} ms, the commit {CommitMs} ms")]
    public static partial void RefusedWarn(
        this ILogger log,
        string capability,
        string place,
        string sqlState,
        string? constraintName,
        string? tableName,
        double durationMs,
        double commitMs,
        Exception refusal);

    /// <summary>Never assumed rolled back: the input is retried with the same <c>Id</c> (4.3 step 7).</summary>
    [LoggerMessage(EventId = 4203, Level = LogLevel.Warning,
        Message = "{Capability}: the commit's outcome of {Place} is unknown after {DurationMs} ms, "
                  + "the commit {CommitMs} ms")]
    public static partial void CommitOutcomeUnknownWarn(
        this ILogger log,
        string capability,
        string place,
        double durationMs,
        double commitMs,
        Exception failure);
}
