using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel;

/// <summary>
/// The envelope of every message (Kernel spec 2.1, 2.2): its <c>Id</c>, its chain and who did it. Every instance is a
/// <see cref="Message{T}"/>; this base is used only where the body's type is unknown — <c>DecisionContext</c>, the
/// logging scope, the header mappers, the event metadata. An entry point takes a <see cref="Message{T}"/> with a
/// concrete <c>T</c>, never this base.
/// </summary>
/// <param name="Id">Computed by the server (2.4), never empty.</param>
/// <param name="CorrelationId">The chain's root, the same for the whole chain; a new chain starts with its own <c>Id</c>.</param>
/// <param name="CausationId">The Id of the message that caused this one (its parent in the chain).</param>
/// <param name="ReceivedAt">UTC (offset 0), stamped once where the message enters (HLD 7.6).</param>
/// <param name="Actor">Who did it (2.3).</param>
public abstract record Message(
    MessageId Id, MessageId CorrelationId, MessageId CausationId, DateTimeOffset ReceivedAt, Actor Actor)
{
    public MessageId Id { get; init => field = Required(value); } = Required(Id);

    public MessageId CorrelationId { get; init => field = Required(value); } = Required(CorrelationId);

    /// <summary>The Id of the message that caused this one (its parent in the chain).</summary>
    public MessageId CausationId { get; init => field = Required(value); } = Required(CausationId);

    public DateTimeOffset ReceivedAt { get; init => field = Utc(value); } = Utc(ReceivedAt);

    public Actor Actor { get; init => field = Required(value); } = Required(Actor);

    /// <summary>The paths of the parts the receiving handler parked (4.9); empty when none. Never a header.</summary>
    public IReadOnlyList<string> ParkedParts { get; init; } = [];

    /// <summary>Owner actions only: SHA-256 of the app's raw request body, from <c>ubi-request-hash</c> (4.5); null otherwise.</summary>
    public byte[]? RequestHash { get; init; }

    /// <summary>An origin starts its chain: its <c>CausationId</c> is its own <c>Id</c> (2.2). A walk up the tree stops here.</summary>
    public bool IsOrigin => CausationId == Id;

    private static TValue Required<TValue>(TValue value) where TValue : class =>
        value ?? throw new ArgumentNullException(nameof(value), "No field of the envelope is ever empty (Kernel spec 2.2).");

    private static DateTimeOffset Utc(DateTimeOffset value) =>
        value.Offset == TimeSpan.Zero
            ? value
            : throw new ArgumentException($"ReceivedAt is UTC (offset 0), not {value:O}.", nameof(value));
}

/// <summary>
/// A message: the envelope and its body, one object in code — apart only on the wire (Kernel spec 2.1). One input is
/// one <see cref="Message{T}"/>, which is one unit of work.
/// </summary>
/// <typeparam name="T">The contract type of the body.</typeparam>
public sealed record Message<T>(
    MessageId Id, MessageId CorrelationId, MessageId CausationId, DateTimeOffset ReceivedAt, Actor Actor, T Body)
    : Message(Id, CorrelationId, CausationId, ReceivedAt, Actor);
