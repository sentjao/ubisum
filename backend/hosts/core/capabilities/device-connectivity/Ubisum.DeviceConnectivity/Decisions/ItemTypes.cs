using System.Diagnostics;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>
/// Which of the protocol's item types this version has code for (the author, 27.12). The others are valid items: their
/// numbers are taken and the batch is acknowledged, but what they say is lost, so each one leaves a <c>Warning</c>.
/// </summary>
public static class ItemTypes
{
    /// <summary>
    /// Every type is named, so that one added to the protocol fails the unit test until it is decided here.
    /// </summary>
    /// <param name="type">The item's type; <c>None</c> when it has no body, or one of a type we do not know: a bad item.</param>
    public static bool IsHandled(Item.BodyOneofCase type) =>
        type switch
        {
            Item.BodyOneofCase.Hello => true,
            Item.BodyOneofCase.Heartbeat => true,
            Item.BodyOneofCase.FaultReport => true,

            Item.BodyOneofCase.IncidentStart => false,
            Item.BodyOneofCase.IncidentClosed => false,
            Item.BodyOneofCase.Position => false,
            Item.BodyOneofCase.Tamper => false,
            Item.BodyOneofCase.BatteryDead => false,
            Item.BodyOneofCase.Ack => false,
            Item.BodyOneofCase.Nack => false,
            Item.BodyOneofCase.OtaReport => false,
            Item.BodyOneofCase.OtaRolledBack => false,
            Item.BodyOneofCase.None => false,

            _ => throw new UnreachableException($"An item type not decided here: {type}"),
        };
}
