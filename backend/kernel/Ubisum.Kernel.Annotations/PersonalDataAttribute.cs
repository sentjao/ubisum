namespace Ubisum.Kernel.Annotations;

/// <summary>
/// Marks a message's property that must carry personal data. Allowed in messages only, refused in events, and
/// redacted in logs (Kernel spec 6.11, chapter 8).
/// </summary>
[AttributeUsage(AttributeTargets.Property)]
public sealed class PersonalDataAttribute : Attribute;
