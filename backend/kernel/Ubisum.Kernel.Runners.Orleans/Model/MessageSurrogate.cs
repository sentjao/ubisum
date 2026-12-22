using Orleans;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>
/// <see cref="Message{T}"/> as a grain call carries it (Kernel spec 2.8 path 2): the message itself knows nothing of
/// Orleans. A piece of the wire: an <c>[Id]</c> is a field's identity, never reused or changed, and a new field takes the
/// next number; the binary samples hold it (1.4).
/// </summary>
/// <typeparam name="T">The contract type of the body, carried as JSON.</typeparam>
[GenerateSerializer]
[Alias("ubi.message")]
public struct MessageSurrogate<T>
{
    [Id(0)]
    public Guid Id;

    [Id(1)]
    public Guid CorrelationId;

    [Id(2)]
    public Guid CausationId;

    [Id(3)]
    public DateTimeOffset ReceivedAt;

    /// <summary>The <c>ubi-actor</c> string (2.3).</summary>
    [Id(4)]
    public string Actor;

    [Id(5)]
    public T Body;

    /// <summary>Empty when none (4.9).</summary>
    [Id(6)]
    public string[] ParkedParts;

    /// <summary>Owner actions only (4.5); null otherwise.</summary>
    [Id(7)]
    public byte[]? RequestHash;
}
