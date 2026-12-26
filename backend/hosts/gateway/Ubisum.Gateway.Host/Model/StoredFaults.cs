namespace Ubisum.Gateway.Host;

/// <summary>
/// The lines of a device's fault report that the server holds, those of earlier batches included (HLD 6.6).
/// </summary>
/// <param name="RecordId">The device's fault record the lines belong to.</param>
/// <param name="FaultIds">The lines' numbers.</param>
internal sealed record StoredFaults(uint RecordId, IReadOnlyList<uint> FaultIds);
