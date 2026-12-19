using System.Diagnostics;

namespace Ubisum.Kernel.Diagnostics;

/// <summary>
/// The Kernel's one <see cref="ActivitySource"/> (Kernel spec 8.2 item 1) and the span of one input (item 2). A static
/// telemetry source is 1.7's exception to "a static class only pure": a test observes it with a listener.
/// </summary>
public static class KernelTelemetry
{
    /// <summary>The source's name, registered in OpenTelemetry's tracing by <c>AddKernelTelemetry</c>.</summary>
    public const string SourceName = "Ubisum.Kernel";

    public static readonly ActivitySource Source =
        new(SourceName, typeof(KernelTelemetry).Assembly.GetName().Version?.ToString());

    /// <summary>
    /// Starts the span of one input, a child of the span already open for it, with the envelope's IDs as tags; the
    /// only place the input's IDs are tagged. <c>null</c> when nothing listens (a unit test), at no cost.
    /// </summary>
    public static Activity? StartHandling<T>(string capability, Message<T> input)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(capability);
        ArgumentNullException.ThrowIfNull(input);

        var activity = Source.StartActivity($"handle {typeof(T).Name}");
        activity?.SetTag(Tags.Capability, capability);
        activity?.SetTag(Tags.InputType, typeof(T).FullName);
        activity?.SetTag(Tags.MessageId, input.Id.ToString());
        activity?.SetTag(Tags.CorrelationId, input.CorrelationId.ToString());
        activity?.SetTag(Tags.CausationId, input.CausationId.ToString());
        activity?.SetTag(Tags.Actor, input.Actor.ToString());
        return activity;
    }

    /// <summary>The input's outcome on its span, at the end.</summary>
    public static void SetOutcome(this Activity? activity, Outcome outcome) => activity?.SetTag(Tags.Outcome, outcome.ToString());

    /// <summary>A failed handling: the span's status <c>Error</c>, the exception added; the caller rethrows (chapter 9).</summary>
    public static void SetFailure(this Activity? activity, Exception exception)
    {
        ArgumentNullException.ThrowIfNull(exception);
        activity?.SetOutcome(Outcome.Failed);
        activity?.SetStatus(ActivityStatusCode.Error, exception.GetType().Name);
        activity?.AddException(exception);
    }

    /// <summary>The span's tag names (8.2 item 2).</summary>
    public static class Tags
    {
        public const string Capability = "ubi.capability";
        public const string InputType = "ubi.input_type";
        public const string MessageId = "ubi.message_id";
        public const string CorrelationId = "ubi.correlation_id";
        public const string CausationId = "ubi.causation_id";
        public const string Actor = "ubi.actor";
        public const string Outcome = "ubi.outcome";
    }
}
