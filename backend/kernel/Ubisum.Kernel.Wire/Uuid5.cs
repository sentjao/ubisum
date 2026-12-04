using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// UUIDv5 by RFC 9562 (Kernel spec 2.5 item 5): SHA-1 over the namespace's 16 bytes, big-endian, and the name's UTF-8
/// bytes; the hash's first 16 bytes, with version 5 and the RFC's variant. .NET has none built in.
/// </summary>
internal static class Uuid5
{
    private const int GuidLength = 16;

    public static Guid Create(Guid @namespace, string name)
    {
        var input = new byte[GuidLength + Encoding.UTF8.GetByteCount(name)];
        @namespace.TryWriteBytes(input, bigEndian: true, out _);
        Encoding.UTF8.GetBytes(name, input.AsSpan(GuidLength));

        Span<byte> uuid = SHA1.HashData(input).AsSpan(0, GuidLength);
        uuid[6] = (byte)((uuid[6] & 0x0F) | 0x50);
        uuid[8] = (byte)((uuid[8] & 0x3F) | 0x80);
        return new Guid(uuid, bigEndian: true);
    }
}
