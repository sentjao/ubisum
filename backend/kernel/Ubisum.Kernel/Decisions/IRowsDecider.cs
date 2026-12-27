namespace Ubisum.Kernel;

/// <summary>
/// A decider whose decision needs table rows beside its stream's state (Kernel spec 4.1; the author, 27.12): in all else
/// an <see cref="IDecider{TState,TEvent}"/>, a stateless singleton of pure functions. The rows are loaded by the
/// capability's load class in the runner's one snapshot with the state, again on every attempt.
/// </summary>
/// <typeparam name="TState">The state of the decider's stream, folded from <see cref="Initial"/> over its events.</typeparam>
/// <typeparam name="TRows">The rows of the decision, as the load class gives them.</typeparam>
/// <typeparam name="TEvent">The events of the decider's streams.</typeparam>
public interface IRowsDecider<TState, TRows, TEvent>
{
    /// <summary>The state of a stream with no events.</summary>
    TState Initial { get; }

    /// <summary>
    /// Decides on one input. A row it changes is given back as it was read (<see cref="Accepted{TEvent}.Update{TRow}"/>);
    /// one it did not find is inserted. Either is decided again when another input has changed it since.
    /// </summary>
    Decision<TEvent> Decide(TState state, TRows rows, Message input, DecisionContext context);

    /// <summary>Applies an event that already happened. Never checks or refuses.</summary>
    TState Evolve(TState state, TEvent e);
}
