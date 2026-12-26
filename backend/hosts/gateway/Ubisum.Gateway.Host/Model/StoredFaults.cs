namespace Ubisum.Gateway.Host;

/// <summary>
/// The parts of a device's fault report that the server holds, those of earlier batches included (HLD 6.6): the device
/// deletes exactly these from its fault record.
/// </summary>
/// <param name="RecordId">
/// The life of the device's fault record, <c>FaultReport.record_id</c>: a record begun anew starts its fault ids again.
/// </param>
/// <param name="FaultIds">
/// The <c>fault_id</c> of each stored <c>FaultRow</c>, of the <c>FaultAccumulators</c> and of the
/// <c>DegradedServices</c>: the device gives them their numbers.
/// </param>
internal sealed record StoredFaults(uint RecordId, IReadOnlyList<uint> FaultIds);
