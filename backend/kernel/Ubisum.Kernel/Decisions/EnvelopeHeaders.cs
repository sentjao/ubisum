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
        var badHeaders = new List<BadHeader>();

        if (!UbiHeaderFormat.TryParseId(Single(UbiHeaders.MessageId), out var id))
        {
            AddBad(UbiHeaders.MessageId);
        }

        if (!UbiHeaderFormat.TryParseId(Single(UbiHeaders.CorrelationId), out var correlationId))
        {
            AddBad(UbiHeaders.CorrelationId);
        }

        if (!UbiHeaderFormat.TryParseId(Single(UbiHeaders.CausationId), out var causationId))
        {
            AddBad(UbiHeaders.CausationId);
        }

        if (!UbiHeaderFormat.TryParseReceivedAt(Single(UbiHeaders.ReceivedAt), out var receivedAt))
        {
            AddBad(UbiHeaders.ReceivedAt);
        }

        if (!UbiHeaderFormat.TryParseActor(Single(UbiHeaders.Actor), out var actor))
        {
            AddBad(UbiHeaders.Actor);
        }

        if (!UbiHeaderFormat.TryParseContractVersion(Single(UbiHeaders.ContractVersion), out var contractVersion))
        {
            AddBad(UbiHeaders.ContractVersion);
        }

        byte[]? requestHash = null;
        if (IsPresent(UbiHeaders.RequestHash)
            && !UbiHeaderFormat.TryParseRequestHash(Single(UbiHeaders.RequestHash), out requestHash))
        {
            AddBad(UbiHeaders.RequestHash);
        }

        // No bad header: every value was parsed, so none of them is null.
        return badHeaders.Count == 0
            ? new ReceivedEnvelope(id!, correlationId!, causationId!, receivedAt, actor!, contractVersion, requestHash)
            : throw new MalformedEnvelopeException(badHeaders);

        bool IsPresent(string name) => valuesOf(name).Count > 0;

        // The header's value; null when it is missing or repeated, and no TryParse accepts null.
        string? Single(string name) => valuesOf(name) is [var value] ? value : null;

        // Not missing: malformed or repeated, also with equal values.
        void AddBad(string name) =>
            badHeaders.Add(new BadHeader(name, IsPresent(name) ? HeaderProblem.Malformed : HeaderProblem.Missing));
    }
}
