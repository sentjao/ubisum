using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>An item of a batch as it came, read and checked by itself (HLD 6.5).</summary>
/// <param name="Index">Its place in the batch, from 0.</param>
/// <param name="Item">The item; of one that cannot be read to its end, the fields before the fault.</param>
/// <param name="QuarantineReason">
/// Why the item cannot be processed: every broken rule, each with its field. Null for a good item.
/// </param>
public sealed record ReceivedItem(int Index, Item Item, string? QuarantineReason);
