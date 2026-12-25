using System.Diagnostics;
using static Ubisum.Kernel.Diagnostics.Tests.Samples;

namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>The span of one input (Kernel spec 8.2 items 1–2), observed with a listener.</summary>
[Collection(TelemetryCollection.Name)]
public sealed class KernelTelemetryTests : IDisposable
{
    private readonly List<Activity> _stopped = [];
    private readonly ActivityListener _listener;

    public KernelTelemetryTests()
    {
        _listener = new ActivityListener
        {
            ShouldListenTo = source => source.Name == KernelTelemetry.SourceName,
            Sample = (ref _) => ActivitySamplingResult.AllDataAndRecorded,
            ActivityStopped = _stopped.Add,
        };
        ActivitySource.AddActivityListener(_listener);
    }

    public void Dispose() => _listener.Dispose();

    [Fact]
    public void The_span_carries_the_envelopes_IDs()
    {
        using (var activity = KernelTelemetry.StartHandling("device-connectivity", Input))
            activity.SetOutcome(Outcome.Accepted);

        var span = Assert.Single(_stopped);
        Assert.Equal("handle Heartbeat", span.DisplayName);
        Assert.Equal("device-connectivity", span.GetTagItem(KernelTelemetry.Tags.Capability));
        Assert.Equal(typeof(Heartbeat).FullName, span.GetTagItem(KernelTelemetry.Tags.InputType));
        Assert.Equal(HeartbeatId.ToString(), span.GetTagItem(KernelTelemetry.Tags.MessageId));
        Assert.Equal(BatchId.ToString(), span.GetTagItem(KernelTelemetry.Tags.CorrelationId));
        Assert.Equal(BatchId.ToString(), span.GetTagItem(KernelTelemetry.Tags.CausationId));
        Assert.Equal(Input.Actor.ToString(), span.GetTagItem(KernelTelemetry.Tags.Actor));
        Assert.Equal("Accepted", span.GetTagItem(KernelTelemetry.Tags.Outcome));
    }

    [Fact]
    public void The_span_is_a_child_of_the_one_open_for_the_input()
    {
        using var parentSpan = new Activity("receive").Start();
        using var activity = KernelTelemetry.StartHandling("device-connectivity", Input);

        Assert.Equal(parentSpan.TraceId, activity!.TraceId);
        Assert.Equal(parentSpan.SpanId, activity.ParentSpanId);
    }

    [Fact]
    public void A_failure_sets_the_error_status_and_keeps_the_exception()
    {
        using (var activity = KernelTelemetry.StartHandling("device-connectivity", Input))
            activity.SetFailure(new TimeoutException("commit"));

        var span = Assert.Single(_stopped);
        Assert.Equal(ActivityStatusCode.Error, span.Status);
        Assert.Equal("Failed", span.GetTagItem(KernelTelemetry.Tags.Outcome));
        Assert.Contains(span.Events, e => e.Name == "exception");
    }

    [Fact]
    public void Nothing_listening_costs_nothing()
    {
        _listener.Dispose();

        Assert.Null(KernelTelemetry.StartHandling("device-connectivity", Input));
    }
}
