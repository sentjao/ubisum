using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>An item of a batch, read and checked by itself (HLD 6.5).</summary>
/// <param name="Index">Its place in the batch, from 0.</param>
/// <param name="Item">
/// The item: a good one without the parts left out, a bad one as it came. Of one that cannot be read to its end, the
/// fields before the fault.
/// </param>
/// <param name="QuarantineReason">
/// Why the item cannot be processed: every broken rule, each with its field. Null for a good item.
/// </param>
/// <param name="LeftOut">
/// The bad parts left out of a good item, each with its path and its fault. Null when there are none.
/// </param>
public sealed record ReceivedItem(int Index, Item Item, string? QuarantineReason, string? LeftOut = null);
