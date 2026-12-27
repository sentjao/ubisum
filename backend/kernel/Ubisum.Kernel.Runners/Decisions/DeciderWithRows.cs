namespace Ubisum.Kernel.Runners;

/// <summary>
/// A decider together with the rows loaded for one attempt, so that from the load on every input is decided alike
/// (Kernel spec 4.3); pure.
/// </summary>
internal sealed class DeciderWithRows<TState, TRows, TEvent>(
    IRowsDecider<TState, TRows, TEvent> decider,
    TRows rows) : IDecider<TState, TEvent>
{
    public TState Initial =>
        decider.Initial;

    public Decision<TEvent> Decide(TState state, Message input, DecisionContext context) =>
        decider.Decide(state, rows, input, context);

    public TState Evolve(TState state, TEvent e) =>
        decider.Evolve(state, e);
}
