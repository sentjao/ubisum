using Ubisum.Device.Protocol.V1;
using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel;
using Ubisum.Kernel.Runners;
using Ubisum.Kernel.Storage;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// What a batch is decided on (Kernel spec 4.1, 4.10): the runner calls it in its snapshot, on every attempt. It reads
/// the batch's items too, for the held FAULT_REPORT lines are found by them.
/// </summary>
internal sealed class DeviceBatchLoader(BatchReader batchReader) : IRowsLoader<DeviceBatch, LoadedBatch>
{
    public async Task<LoadedBatch> LoadAsync(
        ISnapshotReader reader,
        Message<DeviceBatch> input,
        CancellationToken cancellationToken)
    {
        var items = batchReader.ReadItems(input.Body.SignedBatch!);
        var rows = await reader.ReadAsync<DeviceRanges>(
            "select device_id, ranges from processed_ranges where device_id = @deviceId",
            new { deviceId = input.Body.DeviceId },
            cancellationToken);
        var heldFaultLines = await ReadHeldFaultLinesAsync(reader, input.Body.DeviceId, items, cancellationToken);
        return new LoadedBatch(items, rows.SingleOrDefault(), heldFaultLines);
    }

    /// <summary>All the held lines of the batch's fault records; most batches have none, and then nothing is read.</summary>
    private static async Task<IReadOnlyList<FaultLineKey>> ReadHeldFaultLinesAsync(
        ISnapshotReader reader,
        Guid? deviceId,
        IReadOnlyList<ReceivedItem> items,
        CancellationToken cancellationToken)
    {
        var recordIds = items
            .Where(received => received.QuarantineReason is null)
            .Select(received => received.Item)
            .Where(item => item.BodyCase == Item.BodyOneofCase.FaultReport)
            .Select(item => (long)item.FaultReport.RecordId)
            .Distinct()
            .ToArray();
        if (recordIds.Length == 0)
        {
            return [];
        }

        return await reader.ReadAsync<FaultLineKey>(
            "select record_id, fault_id from fault_report_lines "
            + "where device_id = @deviceId and record_id = any(@recordIds)",
            new { deviceId, recordIds },
            cancellationToken);
    }
}
