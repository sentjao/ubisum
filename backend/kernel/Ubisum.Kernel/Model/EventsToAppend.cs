namespace Ubisum.Kernel;

/// <summary>
/// The events an acceptance appends to one stream (Kernel spec 4.9): nothing is written before the runner's commit. With
/// no version: the runner sets the one it loaded (4.3 step 1). Made only by <see cref="Accepted{TEvent}"/>; read by the
/// runner.
/// </summary>
public sealed record EventsToAppend<TEvent>
{
    internal EventsToAppend(Guid streamId, IReadOnlyList<TEvent> events)
    {
        if (streamId == Guid.Empty)
            throw new ArgumentException("A stream's ID is never empty.", nameof(streamId));
        if (Require.NoNulls(events, nameof(events)).Count == 0)
            throw new ArgumentException("An append has events; an accepted no-op writes nothing.", nameof(events));

        StreamId = streamId;
        Events = events;
    }

    public Guid StreamId { get; }

    public IReadOnlyList<TEvent> Events { get; }
}
