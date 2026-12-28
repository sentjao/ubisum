namespace Ubisum.DeviceConnectivity;

/// <summary>What a batch is decided on: its items and the device's rows, read in the runner's snapshot.</summary>
/// <param name="Items">The batch's items in its order, the bad ones among them.</param>
/// <param name="Ranges">The device's row of item numbers; null before its first item.</param>
/// <param name="HeldFaultLines">
/// The FAULT_REPORT lines already held of the fault record the batch speaks of; empty when it has no good FAULT_REPORT.
/// </param>
public sealed record LoadedBatch(
    IReadOnlyList<ReceivedItem> Items,
    DeviceRanges? Ranges,
    IReadOnlyList<FaultLineKey> HeldFaultLines);
