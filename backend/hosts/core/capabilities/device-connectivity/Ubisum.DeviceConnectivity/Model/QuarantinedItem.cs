namespace Ubisum.DeviceConnectivity;

/// <summary>
/// An item kept as it came, a row of the table <c>quarantined_items</c> (HLD 6.5, 9.5): one which cannot be processed, or
/// a FAULT_REPORT with bad parts, whose good lines are stored beside it. It is a bug of the firmware or of the protocol,
/// kept for whoever looks for it: the row is never processed further, and the device is not told that it was bad.
/// </summary>
/// <param name="DeviceId">The device.</param>
/// <param name="MessageId">The <c>Id</c> of the batch it came in, as in the logs.</param>
/// <param name="ItemIndex">Its place in that batch, from 0: an item without a number is found by it.</param>
/// <param name="Seq">The item's number; null when it has none.</param>
/// <param name="ReceivedAt">When its batch came to the Gateway; the row is kept for 12 months (HLD 9.10).</param>
/// <param name="Reason">Every broken rule, each with its field.</param>
/// <param name="Content">
/// The item in JSON, <c>"****"</c> in place of every value that says where the device was. Text and not <c>jsonb</c>,
/// which refuses the character U+0000, and a bad item may hold it. Of an item that cannot be read to its end, the fields
/// before the fault.
/// </param>
public sealed record QuarantinedItem(
    Guid DeviceId,
    Guid MessageId,
    int ItemIndex,
    long? Seq,
    DateTimeOffset ReceivedAt,
    string Reason,
    string Content);
