using System.Collections;
using System.Text;
using Buf.Validate;
using Google.Protobuf;
using Google.Protobuf.Reflection;

namespace Ubisum.Kernel.Protobuf;

/// <summary>Reads the <c>buf.validate</c> rules of a .proto from its compiled descriptor (Kernel spec 6.9 item 3).</summary>
internal static class SizeRuleReader
{
    private const string _list = "repeated.";
    private const string _items = "repeated.items.";

    private static readonly string[] _integers =
    [
        "int32", "int64", "uint32", "uint64", "sint32", "sint64", "fixed32", "fixed64", "sfixed32", "sfixed64",
    ];

    public static FieldBounds BoundsOf(FieldDescriptor field)
    {
        var rules = SetRules(field.GetOptions()?.GetExtension(ValidateExtensions.Field)).ToList();
        return new FieldBounds(
            field,
            OnList: [.. rules.Where(rule => IsOnList(rule.Name)).Select(rule => ToSizeRule(rule.Name, rule.Bound))],
            OnValue: [.. rules.Where(rule => !IsOnList(rule.Name)).Select(rule => ToSizeRule(rule.Name, rule.Bound))]);
    }

    /// <summary>What the check of sizes does not know in this message, each by its place: empty when all is known.</summary>
    public static IEnumerable<string> UnknownIn(MessageDescriptor message) =>
    [
        .. UnknownRulesOf(message),
        .. message.Oneofs.SelectMany(UnknownRulesOf),
        .. message.Fields.InFieldNumberOrder().SelectMany(UnknownRulesOf),
    ];

    private static IEnumerable<string> UnknownRulesOf(MessageDescriptor message) =>
        SetRules(message.GetOptions()?.GetExtension(ValidateExtensions.Message))
            .Select(rule => $"{message.FullName}: {rule.Name}");

    private static IEnumerable<string> UnknownRulesOf(OneofDescriptor oneof) =>
        SetRules(oneof.GetOptions()?.GetExtension(ValidateExtensions.Oneof))
            .Select(rule => $"{oneof.FullName}: {rule.Name}");

    private static IEnumerable<string> UnknownRulesOf(FieldDescriptor field)
    {
        if (field.IsMap)
        {
            return [$"{field.FullName}: a map"];
        }

        var bounds = BoundsOf(field);
        return bounds.OnList
            .Concat(bounds.OnValue)
            .Where(rule => rule.IsKeptBy is null)
            .Select(rule => $"{field.FullName}: {rule.Text}");
    }

    /// <summary>The rules written in the .proto, flat: <c>repeated.items.uint32.lte</c> with its bound.</summary>
    private static IEnumerable<(string Name, object Bound)> SetRules(IMessage? rules, string prefix = "")
    {
        if (rules is null)
        {
            return [];
        }

        var set = rules.Descriptor.Fields.InFieldNumberOrder().Where(field => field.IsSetIn(rules));
        return set.SelectMany(field => field.Accessor.GetValue(rules) switch
        {
            IMessage nested => SetRules(nested, $"{prefix}{field.Name}."),
            var bound => [($"{prefix}{field.Name}", bound)],
        });
    }

    private static bool IsOnList(string name) =>
        name.StartsWith(_list, StringComparison.Ordinal) && !name.StartsWith(_items, StringComparison.Ordinal);

    private static SizeRule ToSizeRule(string name, object bound) =>
        new($"{name} = {bound}", CheckOf(name.Replace(_items, "", StringComparison.Ordinal), bound));

    private static Func<object, bool>? CheckOf(string name, object bound) =>
        name switch
        {
            "repeated.max_items" => value => ((ICollection)value).Count <= Number(bound),
            "string.max_bytes" => value => Encoding.UTF8.GetByteCount((string)value) <= Number(bound),
            "bytes.max_len" => value => ((ByteString)value).Length <= Number(bound),
            "bytes.len" => value => ((ByteString)value).Length == Number(bound),
            _ when IsOnInteger(name, "gte") => value => Number(value) >= Number(bound),
            _ when IsOnInteger(name, "lte") => value => Number(value) <= Number(bound),
            _ => null,
        };

    private static bool IsOnInteger(string name, string rule) =>
        _integers.Any(kind => name == $"{kind}.{rule}");

    /// <summary>Any integer of protobuf without a loss: decimal holds both int64 and uint64.</summary>
    private static decimal Number(object integer) =>
        Convert.ToDecimal(integer);
}
