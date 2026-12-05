namespace Ubisum.Kernel.Wire;

/// <summary>
/// A GUID as 16 bytes on the wire (Kernel spec 2.9): RFC 9562 byte order, the bytes as the text reads — every
/// <c>kid</c> and <c>deviceId</c> with the firmware. .NET's <c>Guid.ToByteArray()</c> and <c>new Guid(byte[])</c> use
/// Microsoft's layout (the first three fields little-endian); the Kernel converts only here.
/// </summary>
public static class GuidBytesExtensions
{
    /// <summary>The GUID's 16 bytes in RFC 9562 order.</summary>
    public static byte[] ToBigEndianBytes(this Guid id) => id.ToByteArray(bigEndian: true);

    /// <summary>The GUID of 16 bytes in RFC 9562 order — a <c>byte[]</c> or a protobuf <c>ByteString.Span</c>.</summary>
    /// <exception cref="ArgumentException">The length is not 16 (the BCL's own check).</exception>
    public static Guid ToBigEndianGuid(this ReadOnlySpan<byte> bytes) => new(bytes, bigEndian: true);
}
