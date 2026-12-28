namespace Ubisum.DeviceConnectivity;

/// <summary>
/// One line of a device's FAULT_REPORT, a row of the table <c>fault_report_lines</c>. It says of one kind of fault how
/// many times it happened, or is one of the report's two sets: the accumulators or the degraded services. It is kept as
/// first received: the same line sent again never changes it (HLD 6.6).
/// </summary>
/// <param name="DeviceId">The device.</param>
/// <param name="RecordId">
/// The device's fault record the line is from. The device starts a new one, with a new number, when the old one is
/// empty or damaged.
/// </param>
/// <param name="FaultId">The line's number in that record, never given twice.</param>
/// <param name="ReceivedAt">When its batch came to the Gateway; the line is kept for 12 months (HLD 9.10).</param>
/// <param name="Content">
/// The line itself, in JSON: a <c>FaultReport</c> message with this line only, and all the report says of itself: the
/// state the device was in, its firmware version, the breadcrumb. A value the protocol does not name yet, as a new kind
/// of fault, is there by its number; a field it does not have is not there.
/// </param>
public sealed record FaultReportLine(
    Guid DeviceId,
    long RecordId,
    long FaultId,
    DateTimeOffset ReceivedAt,
    string Content)
{
    /// <summary>What a received line is compared with the held ones by. No device in it: a batch has only one.</summary>
    public FaultLineKey Key => new(RecordId, FaultId);
}

/// <summary>What tells one line of a device from another. Never the item's <c>seq</c>: a resend has a new one.</summary>
/// <param name="RecordId">The device's fault record the line is from.</param>
/// <param name="FaultId">The line's number in that record.</param>
public sealed record FaultLineKey(long RecordId, long FaultId);
