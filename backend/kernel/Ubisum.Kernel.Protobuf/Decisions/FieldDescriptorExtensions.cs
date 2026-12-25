using System.Collections;
using Google.Protobuf;
using Google.Protobuf.Reflection;

namespace Ubisum.Kernel.Protobuf;

internal static class FieldDescriptorExtensions
{
    /// <summary>Whether the message holds a value of this field: a list has an item, a field with presence is set.</summary>
    public static bool IsSetIn(this FieldDescriptor field, IMessage message)
    {
        if (field.IsRepeated)
        {
            return ((ICollection)field.Accessor.GetValue(message)).Count > 0;
        }

        return !field.HasPresence || field.Accessor.HasValue(message);
    }
}
