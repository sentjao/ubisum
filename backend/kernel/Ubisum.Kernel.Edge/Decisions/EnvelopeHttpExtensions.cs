using System.Net.Http.Headers;
using Microsoft.AspNetCore.Http;

namespace Ubisum.Kernel.Edge;

/// <summary>
/// The HTTP side of <see cref="EnvelopeHeaders"/> (Kernel spec 2.8 path 3): the caller sets a message's headers on its
/// request, the receiver reads them. The body is the caller's and the relay's own, as JSON.
/// </summary>
public static class EnvelopeHttpExtensions
{
    /// <summary>Replaces the envelope's headers, never adds a second one; the request's other headers stay.</summary>
    /// <param name="headers">The headers of the internal call.</param>
    /// <param name="message">The message whose body the request carries.</param>
    /// <param name="contractVersion">The version of the body's form: <c>Current</c> of its contract's versions class (6.6).</param>
    public static void SetEnvelope(this HttpRequestHeaders headers, Message message, int contractVersion)
    {
        ArgumentNullException.ThrowIfNull(headers);
        var envelope = EnvelopeHeaders.ToHeaders(message, contractVersion);
        foreach (var name in EnvelopeHeaders.Names)
        {
            headers.Remove(name);
        }

        foreach (var (name, value) in envelope)
        {
            headers.Add(name, value);
        }
    }

    /// <summary>
    /// The envelope of a received internal call. Only after the caller's identity is checked: a public endpoint never
    /// reads these headers (2.8 path 3, item 3).
    /// </summary>
    /// <exception cref="MalformedEnvelopeException">A header is missing, malformed or repeated: 400 (9.2).</exception>
    public static ReceivedEnvelope ReadEnvelope(this IHeaderDictionary headers)
    {
        ArgumentNullException.ThrowIfNull(headers);
        return EnvelopeHeaders.ToReceivedEnvelope(name => headers[name]);
    }
}
