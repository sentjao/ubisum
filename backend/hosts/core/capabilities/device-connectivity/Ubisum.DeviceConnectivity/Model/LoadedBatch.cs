using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>What a batch is decided on: its items and the device's row, read in the runner's snapshot.</summary>
/// <param name="Batch">The batch, taken out of its signed message.</param>
/// <param name="Ranges">The device's row; null before its first item.</param>
public sealed record LoadedBatch(Batch Batch, DeviceRanges? Ranges);
