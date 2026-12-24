using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// The relays' log lines (Kernel spec 8.1 item 2), each its own <c>EventId</c> in 4500–4599. A method's name ends with
/// its level. The relay is the top handler of an internal call, so the one error record is here (9.1).
/// </summary>
internal static partial class RelaysLog
{
    /// <summary>A closed gate: a deployment's ordinary course (4.11).</summary>
    [LoggerMessage(EventId = 4500, Level = LogLevel.Information,
        Message = "{Capability}: {InputType} {MessageId} not taken: the gate is closed; the caller sends it again")]
    public static partial void GateClosedInfo(this ILogger log, string capability, string inputType, Guid messageId);

    /// <summary>Our own caller's bug (2.8 path 3, item 4): until it is fixed, its messages do not get through.</summary>
    [LoggerMessage(EventId = 4501, Level = LogLevel.Error,
        Message = "{Capability}: a malformed {InputType} refused with 400")]
    public static partial void MalformedMessageError(this ILogger log, string capability, string inputType, Exception failure);

    /// <summary>A transient failure (9.3 item 1): 503, the caller sends the same message again.</summary>
    [LoggerMessage(EventId = 4502, Level = LogLevel.Warning,
        Message = "{Capability}: the handling of {InputType} did not end; the caller sends it again")]
    public static partial void TransientFailureWarning(this ILogger log, string capability, string inputType, Exception failure);

    /// <summary>Any other failure: a bug of ours, 500.</summary>
    [LoggerMessage(EventId = 4503, Level = LogLevel.Error,
        Message = "{Capability}: the handling of {InputType} failed")]
    public static partial void UnexpectedFailureError(this ILogger log, string capability, string inputType, Exception failure);

    /// <summary>A caller of a newer version than this host's, or a wrong path (9.2).</summary>
    [LoggerMessage(EventId = 4504, Level = LogLevel.Warning,
        Message = "An internal call to {Path}, a route this version does not know; answered with 503")]
    public static partial void UnknownRouteWarning(this ILogger log, string? path);
}
