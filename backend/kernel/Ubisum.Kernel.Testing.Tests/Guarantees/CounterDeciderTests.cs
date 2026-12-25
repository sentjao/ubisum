using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Testing.Tests;

/// <summary>The kit's decider (Kernel spec 4.4): its rules as pure functions, and its notes.</summary>
public sealed class CounterDeciderTests
{
    private static readonly Guid _counterId = new("01935b6e-1c2d-7a00-8000-000000000012");

    private readonly CounterDecider _decider = new();

    [Fact]
    public void A_command_raises_the_counter_to_its_value()
    {
        var accepted = Assert.IsType<Accepted<CounterMoved>>(Decide(3, new RaiseCounter(10)));

        var append = Assert.Single(accepted.Appends);
        Assert.Equal(_counterId, append.StreamId);
        Assert.Equal([new CounterMoved(7)], append.Events);
    }

    [Fact]
    public void A_value_reached_is_already_so() =>
        Assert.True(Assert.IsType<Accepted<CounterMoved>>(Decide(10, new RaiseCounter(10)))
            .AlreadySoCode!.Value.Is(CounterCode.AlreadyReached));

    [Fact]
    public void A_value_over_the_limit_is_refused() =>
        Assert.True(Assert.IsType<Rejected<CounterMoved>>(Decide(0, new RaiseCounter(CounterDecider.Limit + 1)))
            .Code.Is(CounterCode.OverLimit));

    [Fact]
    public void A_fact_moves_the_counter() =>
        Assert.Equal(
            [new CounterMoved(-3)],
            Assert.Single(Assert.IsType<Accepted<CounterMoved>>(Decide(5, new Counted(-3))).Appends).Events);

    [Fact]
    public void An_event_moves_the_state() => Assert.Equal(2, _decider.Evolve(5, new CounterMoved(-3)));

    [Fact]
    public void Each_call_is_noted_and_numbered()
    {
        var numbers = new List<int>();
        _decider.Deciding = numbers.Add;

        Decide(3, new Counted(1));
        Decide(4, new Counted(1));

        Assert.Equal([1, 2], numbers);
        Assert.Equal([3, 4], _decider.Calls.Select(call => call.State));
    }

    private Decision<CounterMoved> Decide<T>(int state, T body)
    {
        var id = Ids.TimerFire(new Guid("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d"));
        var input = new Message<T>(id, id, id, DateTimeOffset.UnixEpoch, Actor.System.Instance, body);
        return _decider.Decide(state, input, new DecisionContext(input, _counterId, InputKind.Fact, Guid.CreateVersion7));
    }
}
