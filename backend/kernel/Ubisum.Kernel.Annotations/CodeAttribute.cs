namespace Ubisum.Kernel.Annotations;

/// <summary>
/// Marks a string from a finite or machine set (a firmware version, a PLMN, a country ISO code): it may go into an
/// event or a message, and the event's validator checks its length (Kernel spec 6.11).
/// </summary>
/// <param name="maxLength">
/// The code's real size, at least 1. A byte, so a negative length or one above 255 does not compile.
/// </param>
/// <exception cref="ArgumentOutOfRangeException"><paramref name="maxLength"/> is 0.</exception>
[AttributeUsage(AttributeTargets.Property)]
public sealed class CodeAttribute(byte maxLength) : Attribute
{
    /// <summary>The longest value the code may have.</summary>
    public byte MaxLength { get; } = maxLength >= 1
        ? maxLength
        : throw new ArgumentOutOfRangeException(nameof(maxLength), maxLength, "A code is at least 1 long.");
}
