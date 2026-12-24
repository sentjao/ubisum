namespace Ubisum.Kernel;

/// <summary>
/// The envelope could not be read from its <c>ubi-*</c> headers (Kernel spec 2.8): our own caller's bug, permanent.
/// One exception names every bad header. 400 on internal HTTP (9.2); a message goes straight to the dead letters (9.3).
/// It is thrown before the body is read, so nothing was handled.
/// </summary>
public sealed class MalformedEnvelopeException(IReadOnlyList<BadHeader> headers)
    : Exception($"The message's envelope is refused: {string.Join(", ", headers)}.")
{
    /// <summary>Every bad header, in the order of <see cref="EnvelopeHeaders.Names"/>; never empty.</summary>
    public IReadOnlyList<BadHeader> Headers { get; } = headers;
}
