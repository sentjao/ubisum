namespace Ubisum.Kernel;

/// <summary>
/// The events an acceptance writes to one stream (Kernel spec 4.9): appended at the version the decision saw, or a new
/// stream. Made only by <see cref="Accepted{TEvent}"/>; read by the runner.
/// </summary>
public sealed record StreamWrite<TEvent>
{
    internal StreamWrite(Guid streamId, long? expectedVersion, IReadOnlyList<TEvent> events)
    {
        if (streamId == Guid.Empty)
            throw new ArgumentException("A stream's ID is never empty.", nameof(streamId));
        if (Require.NoNulls(events, nameof(events)).Count == 0)
            throw new ArgumentException("A write has events; an accepted no-op writes nothing.", nameof(events));

        StreamId = streamId;
        ExpectedVersion = expectedVersion;
        Events = events;
    }

    public Guid StreamId { get; }

    /// <summary>The version the decision saw; <c>null</c> for a new stream.</summary>
    public long? ExpectedVersion { get; }

    /// <summary>Whether the write starts a new stream (Marten's <c>StartStream</c>).</summary>
    public bool StartsStream => ExpectedVersion is null;

    public IReadOnlyList<TEvent> Events { get; }
}
