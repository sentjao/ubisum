namespace Ubisum.DeviceConnectivity;

/// <summary>A device's row: every item number processed for it (HLD 6.8). One row per device.</summary>
/// <param name="DeviceId">The device.</param>
/// <param name="Ranges">The numbers, in the form only <see cref="ProcessedSeqs"/> knows.</param>
public sealed record DeviceRanges(Guid DeviceId, long[] Ranges);
