using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;
using Google.Protobuf;
using Google.Protobuf.Reflection;

namespace Ubisum.Kernel.Protobuf;

/// <summary>
/// A message's JSON by the standard <see cref="JsonFormatter"/>, with <c>"****"</c> in place of the value of every
/// field marked <c>debug_redact</c> in the .proto, at any depth (Kernel spec 6.10 item 2). A map is not looked into:
/// the device protocol has none, and <see cref="ProtoSizeValidator"/> refuses it.
/// </summary>
internal static class SafeJson
{
    private const string _hidden = "****";

#pragma warning disable UBI0001 // a text for people, not the wire: its quotes stay readable (6.10)
    private static readonly JsonSerializerOptions _readable = new()
    {
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };
#pragma warning restore UBI0001

    public static string Of(IMessage message)
    {
        var json = JsonNode.Parse(JsonFormatter.Default.Format(message))!.AsObject();
        HideMarked(json, message.Descriptor);
        return json.ToJsonString(_readable);
    }

    private static void HideMarked(JsonObject json, MessageDescriptor message)
    {
        var written = message.Fields
            .InFieldNumberOrder()
            .Where(field => json.ContainsKey(field.JsonName));
        foreach (var field in written)
        {
            if (IsMarked(field))
            {
                json[field.JsonName] = _hidden;
            }
            else if (field.FieldType == FieldType.Message)
            {
                MessagesIn(json[field.JsonName])
                    .ToList()
                    .ForEach(nested => HideMarked(nested, field.MessageType));
            }
        }
    }

    private static bool IsMarked(FieldDescriptor field) =>
        field.GetOptions()?.DebugRedact == true;

    /// <summary>The message of a single field, or every message of a list.</summary>
    private static IEnumerable<JsonObject> MessagesIn(JsonNode? value) =>
        value is JsonArray list
            ? list.OfType<JsonObject>()
            : [value!.AsObject()];
}
