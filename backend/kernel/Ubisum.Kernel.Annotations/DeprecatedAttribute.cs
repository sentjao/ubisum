namespace Ubisum.Kernel.Annotations;

/// <summary>
/// Marks what a contract keeps but no longer uses: a field, a type, an enum member or a released grain method.
/// Nothing is removed from a contract; the mark is for the eyes (Kernel spec 7.8).
/// </summary>
[AttributeUsage(AttributeTargets.Property | AttributeTargets.Class | AttributeTargets.Field | AttributeTargets.Method)]
public sealed class DeprecatedAttribute : Attribute;
