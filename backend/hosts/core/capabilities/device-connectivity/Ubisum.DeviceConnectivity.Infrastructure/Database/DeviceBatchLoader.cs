using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel;
using Ubisum.Kernel.Runners;
using Ubisum.Kernel.Storage;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// What a batch is decided on (Kernel spec 4.1, 4.10): the runner calls it in its snapshot, on every attempt. It opens
/// the batch too, for later rows are found by the batch's items (plan row 1.24d).
/// </summary>
internal sealed class DeviceBatchLoader : IRowsLoad<DeviceBatch, LoadedBatch>
{
    public async Task<LoadedBatch> LoadAsync(
        ISnapshotReader reader,
        Message<DeviceBatch> input,
        CancellationToken cancellationToken)
    {
        var batch = SignedBatch.Open(input.Body.SignedBatch!);
        var ranges = await reader.ReadAsync<DeviceRanges>(
            "select device_id, ranges from processed_ranges where device_id = @deviceId",
            new { deviceId = input.Body.DeviceId },
            cancellationToken);
        return new LoadedBatch(batch, ranges.SingleOrDefault());
    }
}
