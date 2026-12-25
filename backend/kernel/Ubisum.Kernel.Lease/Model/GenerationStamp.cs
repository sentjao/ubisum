using System.Globalization;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// A generation's stamp, KERNEL_GENERATION (Kernel spec 4.11, "The generation", item 1): the deployment's time in UTC,
/// written by the Core's Bicep as <c>yyyyMMddTHHmmssfffffffZ</c>. Generations are ordered by it — newer means deployed
/// later — so it is compared as a time, never as a string (the author, 16.12). The text is parsed once at the boundary
/// (the environment, the row) and written back in the same format, byte for byte: it is the row's key.
/// </summary>
public readonly record struct GenerationStamp : IComparable<GenerationStamp>
{
    private const string _format = "yyyyMMdd'T'HHmmssfffffff'Z'";

    private GenerationStamp(DateTime utc) => Utc = utc;

    /// <summary>The deployment's time, <see cref="DateTimeKind.Utc"/>, to the tick (100 ns): the format's seven digits.</summary>
    public DateTime Utc { get; }

    /// <summary>The stamp from its text; a text in any other format throws <see cref="FormatException"/>.</summary>
    public static GenerationStamp Parse(string text) =>
        new(DateTime.ParseExact(
            text,
            _format,
            CultureInfo.InvariantCulture,
            DateTimeStyles.AssumeUniversal | DateTimeStyles.AdjustToUniversal));

    public static bool operator >(GenerationStamp left, GenerationStamp right) => left.Utc > right.Utc;

    public static bool operator <(GenerationStamp left, GenerationStamp right) => left.Utc < right.Utc;

    public int CompareTo(GenerationStamp other) => Utc.CompareTo(other.Utc);

    /// <summary>The stamp's text, as Bicep wrote it and as the row's key holds it.</summary>
    public override string ToString() => Utc.ToString(_format, CultureInfo.InvariantCulture);
}
