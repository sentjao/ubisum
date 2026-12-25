using Google.Protobuf.Reflection;

namespace Ubisum.Kernel.Protobuf;

/// <summary>A field with its bounds: those on the whole list, and those on its value or on each item of the list.</summary>
internal sealed record FieldBounds(
    FieldDescriptor Field,
    IReadOnlyList<SizeRule> OnList,
    IReadOnlyList<SizeRule> OnValue);
