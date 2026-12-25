using System.Diagnostics.CodeAnalysis;
using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// A message's <c>Id</c> (Kernel spec 2.4): always computed by the server — a UUIDv5 of <see cref="Ids"/>, or one
/// parsed from its text, taken as is. From a <see cref="Guid"/> only by <see cref="FromStorage"/>, which an analyzer
/// allows only in the Kernel's own assemblies; so a <c>Guid.NewGuid()</c> cannot become an <c>Id</c> by mistake (the
/// compiler first, 7.4): a repeat must get the same <c>Id</c>, or it is not recognised as a duplicate.
/// </summary>
public sealed record MessageId
{
    private const int _guidLength = 16;
    private const string _textFormat = "D";

    private MessageId(Guid value) => Value = value;

    /// <summary>The <c>Id</c> as a GUID, for the libraries at the Kernel's boundary (Wolverine, Marten).</summary>
    public Guid Value { get; }

    /// <summary>The <c>D</c> format, lower case — the form on the wire (2.8).</summary>
    public override string ToString() => Value.ToString(_textFormat);

    /// <summary>
    /// An <c>Id</c> from its text — only the canonical form <see cref="ToString"/> writes, nothing guessed: a
    /// received <c>Id</c> is taken as is. The empty GUID is refused: never a message's <c>Id</c> (2.2).
    /// </summary>
    public static bool TryParse([NotNullWhen(true)] string? value, [NotNullWhen(true)] out MessageId? id)
    {
        id = Guid.TryParseExact(value, _textFormat, out var guid)
             && guid != Guid.Empty
             && guid.ToString(_textFormat) == value
            ? new MessageId(guid)
            : null;
        return id is not null;
    }

    /// <summary>
    /// An <c>Id</c> the Kernel itself stored as a GUID — the Orleans surrogate, a pending input's <c>parent_id</c>
    /// (2.4). Allowed only in the Kernel's own assemblies, <c>Ubisum.Kernel.*</c>: an analyzer rule (1.4 item 2).
    /// </summary>
    /// <exception cref="ArgumentException"><paramref name="value"/> is empty — never a stored <c>Id</c>, only our bug.</exception>
    public static MessageId FromStorage(Guid value) =>
        value != Guid.Empty
            ? new MessageId(value)
            : throw new ArgumentException("A stored Id is never empty.", nameof(value));

    /// <summary>UUIDv5 by RFC 9562 of a namespace and a name (2.5) — only <see cref="Ids"/> calls it.</summary>
    internal static MessageId Create(Guid @namespace, string name) => new(Uuid5(@namespace, name));

    /// <summary>
    /// SHA-1 over the namespace's 16 bytes, big-endian, and the name's UTF-8 bytes; the hash's first 16 bytes, with
    /// version 5 and the RFC's variant. .NET has none built in.
    /// </summary>
    private static Guid Uuid5(Guid @namespace, string name)
    {
        var input = new byte[_guidLength + Encoding.UTF8.GetByteCount(name)];
        @namespace.TryWriteBytes(input, bigEndian: true, out _);
        Encoding.UTF8.GetBytes(name, input.AsSpan(_guidLength));

        Span<byte> uuid = SHA1.HashData(input).AsSpan(0, _guidLength);
        uuid[6] = (byte)((uuid[6] & 0x0F) | 0x50);
        uuid[8] = (byte)((uuid[8] & 0x3F) | 0x80);
        return new Guid(uuid, bigEndian: true);
    }
}
