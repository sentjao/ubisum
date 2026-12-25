using System.Collections;
using Google.Protobuf;
using Google.Protobuf.Reflection;

namespace Ubisum.Kernel.Protobuf;

/// <summary>
/// Checks a protobuf message against the size bounds of its .proto (Kernel spec 6.9): <c>string.max_bytes</c>,
/// <c>bytes.len</c> and <c>max_len</c>, <c>repeated.max_items</c>, and an integer's <c>gte</c> and <c>lte</c>, which
/// bound its size in the device's memory. The bounds are read from the compiled descriptors once, when the validator is
/// made, so a host makes it at its start.
/// </summary>
public sealed class ProtoSizeValidator
{
    private readonly Dictionary<MessageDescriptor, IReadOnlyList<FieldBounds>> _boundsByMessage = [];

    /// <param name="messages">The top-level messages to check; the messages inside them are found by themselves.</param>
    /// <exception cref="NotSupportedException">The .proto holds a rule this check does not know, so it would be silently
    /// unchecked; every such rule is named.</exception>
    public ProtoSizeValidator(params MessageDescriptor[] messages)
    {
        ArgumentNullException.ThrowIfNull(messages);
        messages.ToList().ForEach(ReadBounds);
        ThrowIfAnyRuleIsUnknown();
    }

    /// <summary>Every broken bound with its path, in the order of the .proto; empty when the message keeps them all.</summary>
    /// <exception cref="ArgumentException">The message's type was not given to the constructor.</exception>
    public IReadOnlyList<SizeViolation> Validate(IMessage message)
    {
        ArgumentNullException.ThrowIfNull(message);
        if (!_boundsByMessage.ContainsKey(message.Descriptor))
        {
            throw new ArgumentException(
                $"{message.Descriptor.FullName} was not given to the validator.",
                nameof(message));
        }

        return [.. ViolationsIn(message, parent: "")];
    }

    private void ReadBounds(MessageDescriptor message)
    {
        if (_boundsByMessage.ContainsKey(message))
        {
            return;
        }

        var fields = message.Fields.InFieldNumberOrder();
        _boundsByMessage.Add(message, [.. fields.Select(SizeRuleReader.BoundsOf)]);
        fields
            .Where(field => field.FieldType == FieldType.Message)
            .Select(field => field.MessageType)
            .ToList()
            .ForEach(ReadBounds);
    }

    private void ThrowIfAnyRuleIsUnknown()
    {
        var unknown = _boundsByMessage.Keys.SelectMany(SizeRuleReader.UnknownIn).ToList();
        if (unknown.Count > 0)
        {
            throw new NotSupportedException(
                "The .proto holds rules that ProtoSizeValidator does not check: "
                + $"{string.Join("; ", unknown)}.");
        }
    }

    private IEnumerable<SizeViolation> ViolationsIn(IMessage message, string parent) =>
        _boundsByMessage[message.Descriptor]
            .Where(bounds => bounds.Field.IsSetIn(message))
            .SelectMany(bounds => ViolationsOf(
                bounds,
                bounds.Field.Accessor.GetValue(message),
                $"{parent}{bounds.Field.Name}"));

    private IEnumerable<SizeViolation> ViolationsOf(FieldBounds bounds, object value, string path) =>
        value is IList list
            ?
            [
                .. Broken(bounds.OnList, list, path),
                .. ViolationsOfItems(bounds, list, path),
            ]
            : ViolationsOfOne(bounds, value, path);

    private IEnumerable<SizeViolation> ViolationsOfItems(
        FieldBounds bounds,
        IList list,
        string path) =>
        list
            .Cast<object>()
            .SelectMany((item, index) => ViolationsOfOne(bounds, item, $"{path}[{index}]"));

    private IEnumerable<SizeViolation> ViolationsOfOne(
        FieldBounds bounds,
        object value,
        string path) =>
        value is IMessage nested
            ? ViolationsIn(nested, $"{path}.")
            : Broken(bounds.OnValue, value, path);

    private static IEnumerable<SizeViolation> Broken(
        IReadOnlyList<SizeRule> rules,
        object value,
        string path) =>
        rules
            .Where(rule => rule.IsKeptBy?.Invoke(value) == false)
            .Select(rule => new SizeViolation(path, rule.Text));
}
