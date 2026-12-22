namespace Ubisum.Kernel.Runners;

/// <summary>One input being handled: what every step of its life cycle needs (Kernel spec 4.3).</summary>
/// <param name="Decider">The stream's decider.</param>
/// <param name="StreamId">The stream the receiving runner set (HLD 7.6).</param>
/// <param name="Input">The input.</param>
/// <param name="Kind">Its kind, said by the entry it came through (4.2).</param>
internal sealed record Handling<TState, TEvent, T>(
    IDecider<TState, TEvent> Decider,
    Guid StreamId,
    Message<T> Input,
    InputKind Kind)
    where TEvent : notnull;
