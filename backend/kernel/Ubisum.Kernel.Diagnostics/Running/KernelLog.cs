using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Diagnostics;

/// <summary>The Kernel's log lines, source-generated (Kernel spec 8.1 item 2).</summary>
public static partial class KernelLog
{
    /// <summary>
    /// The outcome line: one per handled message, at the end — the only line with the envelope's IDs (8.2 item 3).
    /// The IDs not in the text are fields of the line all the same.
    /// </summary>
    public static void Handled<T>(this ILogger log, string capability, Message<T> input, Outcome outcome, TimeSpan elapsed)
    {
        ArgumentNullException.ThrowIfNull(input);
        log.Handled(
            capability,
            typeof(T).FullName ?? typeof(T).Name,
            input.Id.Value,
            input.CorrelationId.Value,
            input.CausationId.Value,
            input.Actor.ToString(),
            outcome,
            elapsed);
    }

#pragma warning disable SYSLIB1015 // The IDs not in the text are fields of the line all the same (8.2 item 3).
    [LoggerMessage(EventId = 1, Level = LogLevel.Information,
        Message = "{Capability} handled {InputType} {MessageId}: {Outcome} in {Elapsed}")]
    public static partial void Handled(this ILogger log, string capability, string inputType, Guid messageId,
        Guid correlationId, Guid causationId, string actor, Outcome outcome, TimeSpan elapsed);
#pragma warning restore SYSLIB1015
}
