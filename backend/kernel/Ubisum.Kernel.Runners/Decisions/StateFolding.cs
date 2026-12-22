namespace Ubisum.Kernel.Runners;

/// <summary>A stream's state: <c>Evolve</c> folded over its events from <c>Initial</c> (Kernel spec 4.3 step 1); pure.</summary>
internal static class StateFolding
{
    public static TState StateOf<TState, TEvent>(IDecider<TState, TEvent> decider, IReadOnlyList<object> events) =>
        events.Cast<TEvent>().Aggregate(decider.Initial, decider.Evolve);
}
