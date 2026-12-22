namespace Ubisum.Kernel;

/// <summary>
/// Accepted (Kernel spec 4.1, 4.9): the events to append, one entry per stream, and the parts of the input to
/// quarantine; with no events it may carry an "already so" code. Immutable: each step returns a new acceptance, so every
/// step is a whole decision and is checked at once.
/// </summary>
public sealed record Accepted<TEvent> : Decision<TEvent>
{
    internal Accepted(IReadOnlyList<EventsToAppend<TEvent>> appends, IReadOnlyList<QuarantinedPart> quarantinedParts, DecisionCode? alreadySo)
    {
        Appends = appends;
        QuarantinedParts = quarantinedParts;
        AlreadySoCode = alreadySo;
    }

    /// <summary>One per stream, in the order the decider gave them.</summary>
    public IReadOnlyList<EventsToAppend<TEvent>> Appends { get; }

    /// <summary>The parts never processed further, each with its reason (4.9).</summary>
    public IReadOnlyList<QuarantinedPart> QuarantinedParts { get; }

    /// <summary>The capability's code when the goal already holds (4.1); only with no events.</summary>
    public DecisionCode? AlreadySoCode { get; }

    /// <summary>
    /// Events appended to a stream: the decision's own, or a new one with its ID from
    /// <see cref="DecisionContext.NewStreamId"/> (4.9). The decider never says a version, nor whether the stream exists
    /// (4.3 step 1; the author, 22.12): the runner sets the version it loaded and creates a stream that is not there.
    /// </summary>
    public Accepted<TEvent> Append(Guid streamId, params IEnumerable<TEvent> events)
    {
        ArgumentNullException.ThrowIfNull(events);
        return With(new EventsToAppend<TEvent>(streamId, [.. events]));
    }

    /// <summary>A part of the input quarantined beside the writes (4.9), at its path in the received envelope.</summary>
    public Accepted<TEvent> QuarantinePart(string path, string reason) =>
        new(Appends, [.. QuarantinedParts, new QuarantinedPart(path, reason)], AlreadySoCode);

    private Accepted<TEvent> With(EventsToAppend<TEvent> append)
    {
        if (AlreadySoCode is not null)
            throw new InvalidOperationException("\"Already so\" means nothing to write (4.1).");
        if (Appends.Any(a => a.StreamId == append.StreamId))
            throw new InvalidOperationException($"One append per stream (4.9); {append.StreamId} has one already.");
        return new Accepted<TEvent>([.. Appends, append], QuarantinedParts, AlreadySoCode);
    }
}
