using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel;

/// <summary>
/// An input's <c>Id</c> was already used for another request: another input type or another body (Kernel spec 4.5; HLD
/// 11.4) — the app's bug, never "already done". Permanent: a retry meets the same row (9.3); the client gets 422 (9.2).
/// </summary>
public sealed class KeyReusedException(MessageId id, string storedType, string receivedType)
    : Exception(
        $"The Id {id} of this {receivedType} was already used for another request, a {storedType}: "
        + "the same key with another type or body (Kernel spec 4.5)")
{
    public MessageId Id { get; } = id;

    /// <summary>The input type of the request committed under this <c>Id</c>.</summary>
    public string StoredType { get; } = storedType;

    /// <summary>The input type received now; equal to <see cref="StoredType"/> when only the body differs.</summary>
    public string ReceivedType { get; } = receivedType;
}
