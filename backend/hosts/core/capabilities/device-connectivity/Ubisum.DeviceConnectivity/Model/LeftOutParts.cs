using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>
/// The bad parts left out of a good item (HLD 6.5). The item is processed without them, and it is kept in the quarantine
/// as it came: the device forgets the bad parts too once they are acknowledged (HLD 6.6).
/// </summary>
/// <param name="Reason">Each part by its path in the item, with its fault.</param>
/// <param name="ItemAsItCame">The item with the bad parts.</param>
public sealed record LeftOutParts(string Reason, Item ItemAsItCame);
