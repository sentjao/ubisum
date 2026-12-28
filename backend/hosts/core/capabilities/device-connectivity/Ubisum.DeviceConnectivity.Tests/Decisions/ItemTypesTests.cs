using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Tests;

public sealed class ItemTypesTests
{
    /// <summary>
    /// The protocol's own list of types, not the enum's: a type added to the <c>.proto</c> and not decided in
    /// <see cref="ItemTypes"/> throws here.
    /// </summary>
    [Fact]
    public void Every_type_of_the_protocol_is_decided_and_only_these_are_handled()
    {
        var types = Item.Descriptor.Oneofs
            .Single(oneof => oneof.Name == "body")
            .Fields
            .Select(field => (Item.BodyOneofCase)field.FieldNumber)
            .ToList();

        var handled = types.Where(ItemTypes.IsHandled);

        Assert.Equal(12, types.Count);
        Assert.Equal(
            [Item.BodyOneofCase.Heartbeat, Item.BodyOneofCase.Hello, Item.BodyOneofCase.FaultReport],
            handled.Order());
    }

    [Fact]
    public void An_item_without_a_body_is_not_handled() =>
        Assert.False(ItemTypes.IsHandled(new Item { Seq = 1 }.BodyCase));
}
