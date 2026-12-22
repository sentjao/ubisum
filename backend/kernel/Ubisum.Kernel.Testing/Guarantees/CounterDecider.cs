using System.Collections.Concurrent;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// The guarantee kit's decider, a simple counter (Kernel spec 4.4), and its instrument: it notes each call and lets a
/// test act between the state's load and the commit. A capability's own decider is pure and stateless; this one's rules
/// are too, only the notes are not. One per test.
/// </summary>
public sealed class CounterDecider : IDecider<int, CounterMoved>
{
    /// <summary>The highest value a command may ask for.</summary>
    public const int Limit = 100;

    private readonly ConcurrentQueue<(int State, DecisionContext Context)> _calls = new();

    /// <summary>Each call of <see cref="Decide"/>: the state it was given and its context.</summary>
    public IReadOnlyList<(int State, DecisionContext Context)> Calls => [.. _calls];

    /// <summary>Run inside each call, with its number from 1: after the load, before the commit.</summary>
    public Action<int>? Deciding { get; set; }

    public int Initial => 0;

    public Decision<CounterMoved> Decide(int state, Message input, DecisionContext context)
    {
        ArgumentNullException.ThrowIfNull(input);
        ArgumentNullException.ThrowIfNull(context);
        _calls.Enqueue((state, context));
        Deciding?.Invoke(_calls.Count);
        return input switch
        {
            Message<RaiseCounter> raise => Raise(state, raise.Body.To, context.StreamId),
            Message<Counted> counted => Move(context.StreamId, counted.Body.By),
            _ => throw new ArgumentException($"The counter takes no {input.GetType()}.", nameof(input)),
        };
    }

    public int Evolve(int state, CounterMoved e)
    {
        ArgumentNullException.ThrowIfNull(e);
        return state + e.By;
    }

    private static Decision<CounterMoved> Raise(int state, int to, Guid streamId)
    {
        if (to > Limit)
        {
            return Decision<CounterMoved>.Reject(CounterCode.OverLimit);
        }

        return state >= to
            ? Decision<CounterMoved>.AlreadySo(CounterCode.AlreadyReached)
            : Move(streamId, to - state);
    }

    private static Accepted<CounterMoved> Move(Guid streamId, int by) =>
        Decision<CounterMoved>.Accept().Append(streamId, new CounterMoved(by));
}
