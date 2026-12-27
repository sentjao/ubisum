using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>One input being handled: what every step of its life cycle needs (Kernel spec 4.3).</summary>
/// <param name="LoadDeciderAsync">
/// The stream's decider for one attempt, called in its snapshot: with the rows its decision needs, if it needs any.
/// </param>
/// <param name="StreamId">The stream the receiving runner set (HLD 7.6).</param>
/// <param name="Input">The input.</param>
/// <param name="Kind">Its kind, said by the entry it came through (4.2).</param>
internal sealed record Handling<TState, TEvent, T>(
    Func<ISnapshotReader, CancellationToken, Task<IDecider<TState, TEvent>>> LoadDeciderAsync,
    Guid StreamId,
    Message<T> Input,
    InputKind Kind)
    where TEvent : notnull;
