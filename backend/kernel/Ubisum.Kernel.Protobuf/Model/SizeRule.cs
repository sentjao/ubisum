namespace Ubisum.Kernel.Protobuf;

/// <summary>One <c>buf.validate</c> rule of a field, as the .proto writes it.</summary>
/// <param name="Text">The rule's name and its bound: <c>string.max_bytes = 16</c>.</param>
/// <param name="IsKeptBy">The check of a value; null for a rule that is not a size bound.</param>
internal sealed record SizeRule(string Text, Func<object, bool>? IsKeptBy);
