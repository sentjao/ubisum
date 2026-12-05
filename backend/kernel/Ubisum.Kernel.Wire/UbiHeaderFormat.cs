using System.Diagnostics.CodeAnalysis;
using System.Globalization;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// The value formats of <see cref="UbiHeaders"/> (Kernel spec 2.8), as pure functions. Each <c>TryParse</c> accepts
/// only the canonical form — exactly what its <c>Format</c> writes — and nothing is guessed: a malformed header is our
/// caller's bug (2.2), answered with 400 on HTTP.
/// </summary>
public static class UbiHeaderFormat
{
    private const string ReceivedAtFormat = "yyyy-MM-dd'T'HH:mm:ss.fff'Z'";
    private const int RequestHashLength = 32;

    /// <summary>A message's <c>Id</c> — <c>ubi-message-id</c>, <c>ubi-correlation-id</c>, <c>ubi-causation-id</c>.</summary>
    public static string FormatId(MessageId id) => FormatGuid(id.Value);

    /// <summary>A received message's <c>Id</c>, taken as is.</summary>
    public static bool TryParseId([NotNullWhen(true)] string? value, [NotNullWhen(true)] out MessageId? id)
    {
        id = TryParseGuid(value, out var guid) ? MessageId.Received(guid) : null;
        return id is not null;
    }

    /// <summary>
    /// ISO 8601 UTC with milliseconds. "Now" is truncated to milliseconds where it is taken (2.8), so a finer time
    /// here is a programming error: it would not cross the wire unchanged.
    /// </summary>
    /// <exception cref="ArgumentException"><paramref name="receivedAt"/> has a part finer than a millisecond.</exception>
    public static string FormatReceivedAt(DateTimeOffset receivedAt) =>
        receivedAt.Ticks % TimeSpan.TicksPerMillisecond == 0
            ? receivedAt.UtcDateTime.ToString(ReceivedAtFormat, CultureInfo.InvariantCulture)
            : throw new ArgumentException("Truncate \"now\" to milliseconds where it is taken.", nameof(receivedAt));

    public static bool TryParseReceivedAt([NotNullWhen(true)] string? value, out DateTimeOffset receivedAt) =>
        DateTimeOffset.TryParseExact(value, ReceivedAtFormat, CultureInfo.InvariantCulture,
            DateTimeStyles.AssumeUniversal | DateTimeStyles.AdjustToUniversal, out receivedAt);

    /// <exception cref="ArgumentOutOfRangeException"><paramref name="version"/> is below 1.</exception>
    public static string FormatContractVersion(int version) =>
        version >= 1
            ? version.ToString(CultureInfo.InvariantCulture)
            : throw new ArgumentOutOfRangeException(nameof(version), version, "A contract version starts at 1.");

    public static bool TryParseContractVersion([NotNullWhen(true)] string? value, out int version) =>
        int.TryParse(value, NumberStyles.None, CultureInfo.InvariantCulture, out version)
        && version >= 1
        && FormatContractVersion(version) == value;

    /// <exception cref="ArgumentException"><paramref name="hash"/> is not 32 bytes long.</exception>
    public static string FormatRequestHash(ReadOnlySpan<byte> hash) =>
        hash.Length == RequestHashLength
            ? Convert.ToHexStringLower(hash)
            : throw new ArgumentException("A SHA-256 hash is 32 bytes long.", nameof(hash));

    public static bool TryParseRequestHash([NotNullWhen(true)] string? value, [NotNullWhen(true)] out byte[]? hash)
    {
        hash = value is { Length: RequestHashLength * 2 } && IsLowercaseHex(value) ? Convert.FromHexString(value) : null;
        return hash is not null;
    }

    public static string FormatActor(Actor actor) => actor switch
    {
        Actor.Person person => "person:" + FormatGuid(person.Id),
        Actor.Staff staff => "staff:" + FormatGuid(staff.Id),
        Actor.Device device => "device:" + FormatGuid(device.Id),
        Actor.Login login => "login:" + FormatGuid(login.Id),
        Actor.System => "system",
        _ => throw new ArgumentOutOfRangeException(nameof(actor), actor, "Not an actor kind of Kernel spec 2.3."),
    };

    public static bool TryParseActor([NotNullWhen(true)] string? value, [NotNullWhen(true)] out Actor? actor)
    {
        actor = value == "system" ? Actor.System.Instance : ParseActorWithId(value);
        return actor is not null;
    }

    private static Actor? ParseActorWithId(string? value)
    {
        var colon = value?.IndexOf(':') ?? -1;
        if (colon < 0 || !TryParseGuid(value![(colon + 1)..], out var id))
        {
            return null;
        }

        return value[..colon] switch
        {
            "person" => new Actor.Person(id),
            "staff" => new Actor.Staff(id),
            "device" => new Actor.Device(id),
            "login" => new Actor.Login(id),
            _ => null,
        };
    }

    private static string FormatGuid(Guid id) => id.ToString("D");

    private static bool TryParseGuid([NotNullWhen(true)] string? value, out Guid id) =>
        Guid.TryParseExact(value, "D", out id) && FormatGuid(id) == value;

    private static bool IsLowercaseHex(string value) => value.All(c => char.IsAsciiDigit(c) || c is >= 'a' and <= 'f');
}
