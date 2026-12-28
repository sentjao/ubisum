namespace Ubisum.DeviceConnectivity;

/// <summary>
/// One line of a device's FAULT_REPORT, as first received; a line sent again never changes it (HLD 6.6). One row per
/// line.
/// </summary>
/// <param name="DeviceId">The device.</param>
/// <param name="RecordId">The life of the device's fault record.</param>
/// <param name="FaultId">The line's number in that life, never given twice.</param>
/// <param name="ReceivedAt">When its batch came to the Gateway; the line is kept for 12 months (HLD 9.10).</param>
/// <param name="Content">
/// A <c>FaultReport</c> message with this line only, and all the report says of itself: the device's position, its
/// firmware version, the breadcrumb.
/// </param>
public sealed record FaultReportLine(
    Guid DeviceId,
    long RecordId,
    long FaultId,
    DateTimeOffset ReceivedAt,
    byte[] Content)
{
    public FaultLineKey Key => new(RecordId, FaultId);
}

/// <summary>What tells one line of a device from another. Never the item's <c>seq</c>: a resend has a new one.</summary>
/// <param name="RecordId">The life of the device's fault record.</param>
/// <param name="FaultId">The line's number in that life.</param>
public sealed record FaultLineKey(long RecordId, long FaultId);
