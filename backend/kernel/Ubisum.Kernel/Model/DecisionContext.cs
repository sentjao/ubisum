namespace Ubisum.Kernel;

/// <summary>
/// What the runner gives a decision beside its input and state (Kernel spec 4.1): the decision's "now", the stream it
/// runs for, the input's kind, and new stream IDs. Built by the runner per attempt; the decider never makes one.
/// </summary>
public class DecisionContext
{
    private readonly Func<Guid> _newStreamId;

    /// <param name="input">The input decided on; its <c>ReceivedAt</c> is the decision's "now".</param>
    /// <param name="streamId">The stream the receiving runner set (HLD 7.6); never empty.</param>
    /// <param name="kind">The kind the input's type was registered with (4.2).</param>
    /// <param name="newStreamId">The runner's source of new stream IDs, a UUIDv7 each (HLD 5.1).</param>
    public DecisionContext(Message input, Guid streamId, InputKind kind, Func<Guid> newStreamId)
    {
        ArgumentNullException.ThrowIfNull(input);
        ArgumentNullException.ThrowIfNull(newStreamId);
        if (streamId == Guid.Empty)
            throw new ArgumentException("A decision runs for a stream; its ID is never empty.", nameof(streamId));
        if (!Enum.IsDefined(kind))
            throw new ArgumentOutOfRangeException(nameof(kind), kind, "An input is a command or a fact (4.2).");

        ReceivedAt = input.ReceivedAt;
        StreamId = streamId;
        Kind = kind;
        this._newStreamId = newStreamId;
    }

    /// <summary>The decision's "now": the input's <c>ReceivedAt</c>, the same on every retry (3.2).</summary>
    public DateTimeOffset ReceivedAt { get; }

    public Guid StreamId { get; }

    public InputKind Kind { get; }

    /// <summary>An ID for a stream the decision starts (<see cref="Accepted{TEvent}.Append"/>, 4.9).</summary>
    public Guid NewStreamId()
    {
        var id = _newStreamId();
        return id != Guid.Empty ? id : throw new InvalidOperationException("The runner gave an empty stream ID.");
    }
}

/// <summary>
/// The context of a decision that needs table rows beside its stream's state (Kernel spec 4.1; the author, 27.12): the
/// capability's load class read them in the runner's one snapshot with the state, again on every attempt.
/// </summary>
/// <typeparam name="TRows">The rows of the decision, as the load class gives them.</typeparam>
/// <param name="input">The input decided on.</param>
/// <param name="streamId">The stream the receiving runner set.</param>
/// <param name="kind">The input's kind.</param>
/// <param name="newStreamId">The runner's source of new stream IDs.</param>
/// <param name="rows">The rows loaded for this attempt.</param>
public sealed class DecisionContext<TRows>(
    Message input,
    Guid streamId,
    InputKind kind,
    Func<Guid> newStreamId,
    TRows rows)
    : DecisionContext(input, streamId, kind, newStreamId)
{
    /// <summary>
    /// The rows. One the decision changes is given back as it was read (<see cref="Accepted{TEvent}.Update{TRow}"/>); one
    /// that was not found is inserted. Either is decided again when another input has changed it since.
    /// </summary>
    public TRows Rows { get; } = rows;
}
