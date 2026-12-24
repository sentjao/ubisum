using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel;

/// <summary>
/// A received message's envelope, read before its body (Kernel spec 2.8 path 3, item 1): the version is needed to read
/// the body, since the <c>Up</c> steps stand between the two (6.6). <see cref="ToMessage{T}"/> joins the two.
/// </summary>
/// <param name="ContractVersion">The version of the body's form as it was sent, from 1. <see cref="Message"/> does not carry it (6.6).</param>
/// <param name="RequestHash">Owner actions only (4.5); null otherwise.</param>
public sealed record ReceivedEnvelope(
    MessageId Id,
    MessageId CorrelationId,
    MessageId CausationId,
    DateTimeOffset ReceivedAt,
    Actor Actor,
    int ContractVersion,
    byte[]? RequestHash)
{
    /// <param name="body">The body in its current form, after the <c>Up</c> steps.</param>
    public Message<T> ToMessage<T>(T body) =>
        new(Id, CorrelationId, CausationId, ReceivedAt, Actor, body) { RequestHash = RequestHash };
}
