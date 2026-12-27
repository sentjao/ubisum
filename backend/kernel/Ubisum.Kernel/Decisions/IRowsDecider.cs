namespace Ubisum.Kernel;

/// <summary>
/// A decider whose decision needs table rows beside its stream's state (Kernel spec 4.1; the author, 27.12): they are in
/// its context, <see cref="DecisionContext{TRows}.Rows"/>.
/// </summary>
/// <typeparam name="TState">The state of the decider's stream.</typeparam>
/// <typeparam name="TRows">The rows of the decision, as the capability's load class gives them.</typeparam>
/// <typeparam name="TEvent">The events of the decider's streams.</typeparam>
public interface IRowsDecider<TState, TRows, TEvent> : IDecider<TState, TEvent, DecisionContext<TRows>>;
