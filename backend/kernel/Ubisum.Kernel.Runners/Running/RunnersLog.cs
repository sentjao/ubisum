using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Diagnostics;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// The runner steps' log lines beside the outcome line (Kernel spec 8.1 item 2), each its own <c>EventId</c> in
/// 4400–4499. A method's name ends with its level.
/// </summary>
internal static partial class RunnersLog
{
    /// <summary>
    /// The outcome line of a handling that threw. A <c>Warning</c>, not an <c>Error</c>: the exception goes on to the top
    /// handler, which alone knows whether a retry follows and writes the one error record (9.1).
    /// </summary>
#pragma warning disable SYSLIB1015 // The IDs not in the text are fields of the line all the same (8.2 item 3).
    [LoggerMessage(EventId = 4400, Level = LogLevel.Warning,
        Message = "{Capability} handled {InputType} {MessageId}: Failed in {Elapsed}")]
    public static partial void HandlingFailedWarn(
        this ILogger log,
        string capability,
        string inputType,
        Guid messageId,
        Guid correlationId,
        Guid causationId,
        string actor,
        TimeSpan elapsed,
        Exception failure);

    /// <summary>
    /// The outcome line of an input whose <c>Id</c> was already used for another request (4.5): the app's bug, so a
    /// <c>Warning</c>. Answered, not thrown.
    /// </summary>
    [LoggerMessage(EventId = 4401, Level = LogLevel.Warning,
        Message = "{Capability} handled {InputType} {MessageId}: {Outcome} in {Elapsed}; the Id is already a {StoredType}'s, "
                  + "with another type or body")]
    public static partial void KeyReusedWarn(
        this ILogger log,
        string capability,
        string inputType,
        Guid messageId,
        Guid correlationId,
        Guid causationId,
        string actor,
        Outcome outcome,
        TimeSpan elapsed,
        string storedType);
#pragma warning restore SYSLIB1015
}
