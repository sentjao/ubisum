using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel;

/// <summary>
/// A message's envelope to its <c>ubi-*</c> headers and back (Kernel spec 2.8), the one mapping for Wolverine's messages
/// (path 1) and internal HTTP (path 3); pure. The body is not here: its transport carries it as JSON.
/// </summary>
public static class EnvelopeHeaders
{
    /// <summary>
    /// Every header of the envelope. The sender removes all of them before it sets what <see cref="Write"/> gave, so a
    /// header is replaced, never added a second time, and an old <c>ubi-request-hash</c> does not stay.
    /// </summary>
    public static IReadOnlyList<string> Names { get; } =
    [
        UbiHeaders.MessageId,
        UbiHeaders.CorrelationId,
        UbiHeaders.CausationId,
        UbiHeaders.ReceivedAt,
        UbiHeaders.Actor,
        UbiHeaders.ContractVersion,
        UbiHeaders.RequestHash,
    ];

    /// <summary>The message's headers, each name once; <c>ubi-request-hash</c> only when the message has one.</summary>
    /// <param name="message">The message; its <see cref="Message.ParkedParts"/> are never a header (4.9).</param>
    /// <param name="contractVersion">The version of the body's form: <c>Current</c> of its contract's versions class (6.6).</param>
    public static IReadOnlyDictionary<string, string> Write(Message message, int contractVersion)
    {
        ArgumentNullException.ThrowIfNull(message);
        var headers = new Dictionary<string, string>
        {
            [UbiHeaders.MessageId] = UbiHeaderFormat.FormatId(message.Id),
            [UbiHeaders.CorrelationId] = UbiHeaderFormat.FormatId(message.CorrelationId),
            [UbiHeaders.CausationId] = UbiHeaderFormat.FormatId(message.CausationId),
            [UbiHeaders.ReceivedAt] = UbiHeaderFormat.FormatReceivedAt(message.ReceivedAt),
            [UbiHeaders.Actor] = UbiHeaderFormat.FormatActor(message.Actor),
            [UbiHeaders.ContractVersion] = UbiHeaderFormat.FormatContractVersion(contractVersion),
        };
        if (message.RequestHash is not null)
        {
            headers[UbiHeaders.RequestHash] = UbiHeaderFormat.FormatRequestHash(message.RequestHash);
        }

        return headers;
    }

    /// <summary>The envelope from its headers; every header is checked before the refusal.</summary>
    /// <param name="valuesOf">All the values a header came with, by its name; empty when it did not come.</param>
    /// <exception cref="MalformedEnvelopeException">A header is missing, malformed or repeated.</exception>
    public static ReceivedEnvelope Read(Func<string, IReadOnlyList<string?>> valuesOf)
    {
        ArgumentNullException.ThrowIfNull(valuesOf);
        var headers = new EnvelopeHeaderReader(valuesOf);
        var envelope = new ReceivedEnvelope(
            headers.Required<MessageId>(UbiHeaders.MessageId, UbiHeaderFormat.TryParseId),
            headers.Required<MessageId>(UbiHeaders.CorrelationId, UbiHeaderFormat.TryParseId),
            headers.Required<MessageId>(UbiHeaders.CausationId, UbiHeaderFormat.TryParseId),
            headers.Required<DateTimeOffset>(UbiHeaders.ReceivedAt, UbiHeaderFormat.TryParseReceivedAt),
            headers.Required<Actor>(UbiHeaders.Actor, UbiHeaderFormat.TryParseActor),
            headers.Required<int>(UbiHeaders.ContractVersion, UbiHeaderFormat.TryParseContractVersion),
            headers.Optional<byte[]>(UbiHeaders.RequestHash, UbiHeaderFormat.TryParseRequestHash));
        headers.ThrowIfAnyIsBad();
        return envelope;
    }
}
