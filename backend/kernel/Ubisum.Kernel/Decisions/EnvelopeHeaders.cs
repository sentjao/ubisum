using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel;

/// <summary>
/// A message's envelope to its <c>ubi-*</c> headers and back (Kernel spec 2.8), the one mapping for Wolverine's messages
/// (path 1) and internal HTTP (path 3); pure. The body is not here: its transport carries it as JSON.
/// </summary>
public static class EnvelopeHeaders
{
    /// <summary>
    /// The message's headers. Every header of the envelope is always here, a null value for one the message does not have:
    /// the sender removes that header instead of setting it, so an old <c>ubi-request-hash</c> does not stay.
    /// </summary>
    /// <param name="message">The message; its <see cref="Message.ParkedParts"/> are never a header (4.9).</param>
    /// <param name="contractVersion">The version of the body's form: <c>Current</c> of its contract's versions class (6.6).</param>
    public static IReadOnlyDictionary<string, string?> ToHeaders(Message message, int contractVersion)
    {
        ArgumentNullException.ThrowIfNull(message);
        return new Dictionary<string, string?>
        {
            [UbiHeaders.MessageId] = UbiHeaderFormat.FormatId(message.Id),
            [UbiHeaders.CorrelationId] = UbiHeaderFormat.FormatId(message.CorrelationId),
            [UbiHeaders.CausationId] = UbiHeaderFormat.FormatId(message.CausationId),
            [UbiHeaders.ReceivedAt] = UbiHeaderFormat.FormatReceivedAt(message.ReceivedAt),
            [UbiHeaders.Actor] = UbiHeaderFormat.FormatActor(message.Actor),
            [UbiHeaders.ContractVersion] = UbiHeaderFormat.FormatContractVersion(contractVersion),
            [UbiHeaders.RequestHash] = message.RequestHash is { } hash ? UbiHeaderFormat.FormatRequestHash(hash) : null,
        };
    }

    /// <summary>The envelope from its headers; every header is checked before the refusal.</summary>
    /// <param name="valuesOf">All the values a header came with, by its name; empty when it did not come.</param>
    /// <exception cref="MalformedEnvelopeException">A header is missing, malformed or repeated.</exception>
    public static ReceivedEnvelope ToReceivedEnvelope(Func<string, IReadOnlyList<string?>> valuesOf)
    {
        ArgumentNullException.ThrowIfNull(valuesOf);

        // Each header is parsed once: its value goes to its variable, and whether it is good to the list.
        (string Name, bool IsGood)[] headers =
        [
            (UbiHeaders.MessageId,
                UbiHeaderFormat.TryParseId(Single(valuesOf, UbiHeaders.MessageId), out var id)),
            (UbiHeaders.CorrelationId,
                UbiHeaderFormat.TryParseId(Single(valuesOf, UbiHeaders.CorrelationId), out var correlationId)),
            (UbiHeaders.CausationId,
                UbiHeaderFormat.TryParseId(Single(valuesOf, UbiHeaders.CausationId), out var causationId)),
            (UbiHeaders.ReceivedAt,
                UbiHeaderFormat.TryParseReceivedAt(Single(valuesOf, UbiHeaders.ReceivedAt), out var receivedAt)),
            (UbiHeaders.Actor,
                UbiHeaderFormat.TryParseActor(Single(valuesOf, UbiHeaders.Actor), out var actor)),
            (UbiHeaders.ContractVersion,
                UbiHeaderFormat.TryParseContractVersion(Single(valuesOf, UbiHeaders.ContractVersion), out var version)),
            // Only an owner action has a request hash (4.5): it may be absent, not malformed.
            (UbiHeaders.RequestHash,
                UbiHeaderFormat.TryParseRequestHash(Single(valuesOf, UbiHeaders.RequestHash), out var requestHash)
                || !IsPresent(valuesOf, UbiHeaders.RequestHash)),
        ];
        ThrowIfAnyIsBad(valuesOf, headers);

        // Every required header is good, so none of the values is null.
        return new ReceivedEnvelope(
            id!, correlationId!, causationId!, receivedAt, actor!, version, requestHash);
    }

    /// <summary>One exception names every bad header.</summary>
    private static void ThrowIfAnyIsBad(
        Func<string, IReadOnlyList<string?>> valuesOf, (string Name, bool IsGood)[] headers)
    {
        var badHeaders = headers
            .Where(header => !header.IsGood)
            .Select(header => Bad(valuesOf, header.Name))
            .ToList();
        if (badHeaders.Count > 0)
        {
            throw new MalformedEnvelopeException(badHeaders);
        }
    }

    private static bool IsPresent(Func<string, IReadOnlyList<string?>> valuesOf, string name) =>
        valuesOf(name).Count > 0;

    /// <summary>The header's value; null when it is missing or repeated, and no <c>TryParse</c> accepts null.</summary>
    private static string? Single(Func<string, IReadOnlyList<string?>> valuesOf, string name) =>
        valuesOf(name) is [var value] ? value : null;

    /// <summary>What is wrong with a refused header. A repeated one is malformed, also with equal values.</summary>
    private static BadHeader Bad(Func<string, IReadOnlyList<string?>> valuesOf, string name) =>
        new(name, IsPresent(valuesOf, name) ? HeaderProblem.Malformed : HeaderProblem.Missing);
}
