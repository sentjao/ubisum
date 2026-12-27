namespace Ubisum.Kernel;

/// <summary>
/// A decider (Kernel spec 4.1): a stateless singleton of pure functions, with no DI dependencies. <c>Decide</c> holds
/// the rules, <c>Evolve</c> performs the transition; the runner holds the state of each stream.
/// </summary>
/// <typeparam name="TState">The state of the decider's stream, folded from <see cref="Initial"/> over its events.</typeparam>
/// <typeparam name="TEvent">The events of the decider's streams.</typeparam>
/// <typeparam name="TContext">What the runner gives a decision beside its input and state.</typeparam>
public interface IDecider<TState, TEvent, in TContext>
    where TContext : DecisionContext
{
    /// <summary>The state of a stream with no events.</summary>
    TState Initial { get; }

    /// <summary>
    /// Decides on one input: matches on its <c>Body</c>, so one decider takes the different input types of its stream.
    /// Reads nothing — its "now" is <see cref="DecisionContext.ReceivedAt"/> (3.2).
    /// </summary>
    Decision<TEvent> Decide(TState state, Message input, TContext context);

    /// <summary>Applies an event that already happened. Never checks or refuses.</summary>
    TState Evolve(TState state, TEvent e);
}

/// <summary>A decider whose decision needs its stream's state only: nearly every one.</summary>
/// <typeparam name="TState">The state of the decider's stream.</typeparam>
/// <typeparam name="TEvent">The events of the decider's streams.</typeparam>
public interface IDecider<TState, TEvent> : IDecider<TState, TEvent, DecisionContext>;
