using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>An item of a batch, read and checked (HLD 6.5).</summary>
/// <param name="Index">Its place in the batch, from 0.</param>
/// <param name="Item">
/// The item: a good one without the parts left out, a bad one as it came. Of one that cannot be read to its end, the
/// fields before the fault.
/// </param>
/// <param name="QuarantineReason">
/// Why the item cannot be processed: every broken rule, each with its field. Null for a good item.
/// </param>
/// <param name="LeftOut">The bad parts left out of a good item. Null when there are none.</param>
public sealed record ReceivedItem(int Index, Item Item, string? QuarantineReason, LeftOutParts? LeftOut = null)
{
    /// <summary>A FAULT_REPORT, good or bad.</summary>
    public bool IsFaultReport =>
        Item.BodyCase == Item.BodyOneofCase.FaultReport;

    /// <summary>The item with its bad parts, as the quarantine keeps it.</summary>
    public Item ItemAsItCame =>
        LeftOut?.ItemAsItCame ?? Item;

    /// <summary>
    /// What is wrong with the item, whether it cannot be processed or only some of its parts were left out. Null when
    /// nothing is.
    /// </summary>
    public string? Faults =>
        QuarantineReason ?? LeftOut?.Reason;

    /// <summary>
    /// The FAULT_REPORT whose lines are stored: without its bad parts. Null for a bad one and for the other types.
    /// </summary>
    public FaultReport? GoodFaultReport =>
        QuarantineReason is null
            ? Item.FaultReport
            : null;
}
