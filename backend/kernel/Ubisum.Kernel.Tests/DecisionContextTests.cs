using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Tests;

/// <summary>What the runner gives a decision (Kernel spec 3.2, 4.1).</summary>
public sealed class DecisionContextTests
{
    private static readonly Guid DeviceId = new("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d");
    private static readonly MessageId BatchId = Ids.DeviceBatch(DeviceId, 1042);
    private static readonly DateTimeOffset Received = new(2026, 12, 14, 9, 15, 30, 123, TimeSpan.Zero);
    private static readonly Guid NewStream = new("01935b6e-1c2d-7a00-8000-000000000013");

    private sealed record Heartbeat(int Battery);

    private static readonly Message Input =
        new Message<Heartbeat>(BatchId, BatchId, BatchId, Received, new Actor.Device(DeviceId), new Heartbeat(87));

    private static DecisionContext Context(Func<Guid> newStreamId) => new(Input, DeviceId, InputKind.Fact, newStreamId);

    [Fact]
    public void The_decisions_now_is_the_inputs_ReceivedAt() => Assert.Equal(Received, Context(() => NewStream).ReceivedAt);

    [Fact]
    public void A_new_stream_ID_comes_from_the_runner() => Assert.Equal(NewStream, Context(() => NewStream).NewStreamId());

    [Fact]
    public void An_empty_new_stream_ID_is_refused() =>
        Assert.Throws<InvalidOperationException>(() => Context(() => Guid.Empty).NewStreamId());

    [Fact]
    public void A_decision_runs_for_a_stream() =>
        Assert.Throws<ArgumentException>(() => new DecisionContext(Input, Guid.Empty, InputKind.Fact, () => NewStream));

    [Fact]
    public void An_input_is_a_command_or_a_fact() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => new DecisionContext(Input, DeviceId, default, () => NewStream));
}
