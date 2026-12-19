namespace Ubisum.Kernel;

/// <summary>
/// Accepted (Kernel spec 4.1, 4.9): the writes, one per stream, and the parts of the input to quarantine; with no
/// writes it may carry an "already so" code. Immutable: each step returns a new acceptance, so every step is a whole
/// decision and is checked at once.
/// </summary>
public sealed record Accepted<TEvent> : Decision<TEvent>
{
    internal Accepted(IReadOnlyList<StreamWrite<TEvent>> writes, IReadOnlyList<QuarantinedPart> quarantinedParts, DecisionCode? alreadySo)
    {
        Writes = writes;
        QuarantinedParts = quarantinedParts;
        AlreadySoCode = alreadySo;
    }

    /// <summary>One per stream, in the order the decider gave them.</summary>
    public IReadOnlyList<StreamWrite<TEvent>> Writes { get; }

    /// <summary>The parts never processed further, each with its reason (4.9).</summary>
    public IReadOnlyList<QuarantinedPart> QuarantinedParts { get; }

    /// <summary>The capability's code when the goal already holds (4.1); only with no writes.</summary>
    public DecisionCode? AlreadySoCode { get; }

    /// <summary>Events appended to a stream the decision read, at the version it saw — checked at the commit (4.3 step 6).</summary>
    public Accepted<TEvent> Append(Guid streamId, long expectedVersion, params IEnumerable<TEvent> events)
    {
        ArgumentNullException.ThrowIfNull(events);
        if (expectedVersion <= 0)
            throw new ArgumentOutOfRangeException(nameof(expectedVersion), expectedVersion, "An existing stream has a version.");
        return With(new StreamWrite<TEvent>(streamId, expectedVersion, [.. events]));
    }

    /// <summary>A new stream, its ID from <see cref="DecisionContext.NewStreamId"/> (4.9).</summary>
    public Accepted<TEvent> Start(Guid streamId, params IEnumerable<TEvent> events)
    {
        ArgumentNullException.ThrowIfNull(events);
        return With(new StreamWrite<TEvent>(streamId, null, [.. events]));
    }

    /// <summary>A part of the input quarantined beside the writes (4.9), at its path in the received envelope.</summary>
    public Accepted<TEvent> QuarantinePart(string path, string reason) =>
        new(Writes, [.. QuarantinedParts, new QuarantinedPart(path, reason)], AlreadySoCode);

    private Accepted<TEvent> With(StreamWrite<TEvent> write)
    {
        if (AlreadySoCode is not null)
            throw new InvalidOperationException("\"Already so\" means nothing to write (4.1).");
        if (Writes.Any(w => w.StreamId == write.StreamId))
            throw new InvalidOperationException($"One write per stream (4.9); {write.StreamId} has one already.");
        return new Accepted<TEvent>([.. Writes, write], QuarantinedParts, AlreadySoCode);
    }
}
