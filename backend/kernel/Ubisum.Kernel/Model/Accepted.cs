namespace Ubisum.Kernel;

/// <summary>
/// Accepted (Kernel spec 4.1, 4.9): the events to append, one entry per stream, the table rows to insert or update, and
/// the parts of the input to quarantine; with nothing to write it may carry an "already so" code. Immutable: each step
/// returns a new acceptance, so every step is a whole decision and is checked at once.
/// </summary>
public sealed record Accepted<TEvent> : Decision<TEvent>
{
    internal Accepted(
        IReadOnlyList<EventsToAppend<TEvent>> appends,
        IReadOnlyList<RowChange> rowChanges,
        IReadOnlyList<QuarantinedPart> quarantinedParts,
        DecisionCode? alreadySo)
    {
        Appends = appends;
        RowChanges = rowChanges;
        QuarantinedParts = quarantinedParts;
        AlreadySoCode = alreadySo;
    }

    /// <summary>One per stream, in the order the decider gave them.</summary>
    public IReadOnlyList<EventsToAppend<TEvent>> Appends { get; }

    /// <summary>
    /// The rows of the capability's tables to change, of all its tables together, in the order the decider gave them.
    /// </summary>
    public IReadOnlyList<RowChange> RowChanges { get; }

    /// <summary>The parts never processed further, each with its reason (4.9).</summary>
    public IReadOnlyList<QuarantinedPart> QuarantinedParts { get; }

    /// <summary>The capability's code when the goal already holds (4.1); only with nothing to write.</summary>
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

    /// <summary>
    /// A new row of a table of the capability's storage map (4.9, 5.4), found by the row's type. When another input has
    /// taken its key since, the commit is refused and the input is decided again (4.3, 5.1).
    /// </summary>
    public Accepted<TEvent> Insert<TRow>(TRow row)
        where TRow : notnull =>
        With(new RowInsert<TRow>(row));

    /// <summary>
    /// A row changed (4.9), given also as it was read: when another process has changed or deleted it since, the commit is
    /// a version conflict and the input is decided again (4.3, 5.1).
    /// </summary>
    public Accepted<TEvent> Update<TRow>(TRow read, TRow changed)
        where TRow : notnull =>
        With(new RowUpdate<TRow>(read, changed));

    /// <summary>A part of the input quarantined beside the writes (4.9), at its path in the received envelope.</summary>
    public Accepted<TEvent> QuarantinePart(string path, string reason) =>
        new(Appends, RowChanges, [.. QuarantinedParts, new QuarantinedPart(path, reason)], AlreadySoCode);

    private Accepted<TEvent> With(EventsToAppend<TEvent> append)
    {
        ThrowIfAlreadySo();
        if (Appends.Any(a => a.StreamId == append.StreamId))
            throw new InvalidOperationException($"One append per stream (4.9); {append.StreamId} has one already.");
        return new Accepted<TEvent>([.. Appends, append], RowChanges, QuarantinedParts, AlreadySoCode);
    }

    private Accepted<TEvent> With(RowChange change)
    {
        ThrowIfAlreadySo();
        return new Accepted<TEvent>(Appends, [.. RowChanges, change], QuarantinedParts, AlreadySoCode);
    }

    private void ThrowIfAlreadySo()
    {
        if (AlreadySoCode is not null)
            throw new InvalidOperationException("\"Already so\" means nothing to write (4.1).");
    }
}
