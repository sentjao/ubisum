using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Tests;

/// <summary>What the runner gives a decision (Kernel spec 3.2, 4.1).</summary>
public sealed class DecisionContextTests
{
    private static readonly Guid _deviceId = new("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d");
    private static readonly MessageId _batchId = Ids.DeviceBatch(_deviceId, 1042);
    private static readonly DateTimeOffset _received = new(2026, 12, 14, 9, 15, 30, 123, TimeSpan.Zero);
    private static readonly Guid _newStream = new("01935b6e-1c2d-7a00-8000-000000000013");

    private sealed record Heartbeat(int Battery);

    private static readonly Message _input =
        new Message<Heartbeat>(_batchId, _batchId, _batchId, _received, new Actor.Device(_deviceId), new Heartbeat(87));

    private static DecisionContext Context(Func<Guid> newStreamId) => new(_input, _deviceId, InputKind.Fact, newStreamId);

    [Fact]
    public void The_decisions_now_is_the_inputs_ReceivedAt() => Assert.Equal(_received, Context(() => _newStream).ReceivedAt);

    [Fact]
    public void A_new_stream_ID_comes_from_the_runner() => Assert.Equal(_newStream, Context(() => _newStream).NewStreamId());

    [Fact]
    public void A_context_with_rows_gives_them_beside_what_every_context_gives()
    {
        var context = new DecisionContext<int[]>(_input, _deviceId, InputKind.Fact, () => _newStream, [1, 2]);

        Assert.Equal([1, 2], context.Rows);
        Assert.Equal(
            (_received, _deviceId, InputKind.Fact, _newStream),
            (context.ReceivedAt, context.StreamId, context.Kind, context.NewStreamId()));
    }

    [Fact]
    public void An_empty_new_stream_ID_is_refused() =>
        Assert.Throws<InvalidOperationException>(() => Context(() => Guid.Empty).NewStreamId());

    [Fact]
    public void A_decision_runs_for_a_stream() =>
        Assert.Throws<ArgumentException>(() => new DecisionContext(_input, Guid.Empty, InputKind.Fact, () => _newStream));

    [Fact]
    public void An_input_is_a_command_or_a_fact() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => new DecisionContext(_input, _deviceId, default, () => _newStream));
}
