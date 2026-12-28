using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel.Relays;
using Ubisum.Kernel.Storage;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Device connectivity, as it joins a host (Kernel spec 1.9): <c>builder.AddCapability&lt;DeviceConnectivity&gt;()</c>.
/// </summary>
public sealed class DeviceConnectivity : GrainCapability<IDeviceConnectivityStore>
{
    protected override void Storage(StorageMap map)
    {
        map.Table<DeviceRanges>("processed_ranges", table => table
            .KeyColumn("device_id", row => row.DeviceId)
            .Column("ranges", row => row.Ranges));
        map.Table<FaultReportLine>("fault_report_lines", table => table
            .KeyColumn("device_id", row => row.DeviceId)
            .KeyColumn("record_id", row => row.RecordId)
            .KeyColumn("fault_id", row => row.FaultId)
            .Column("received_at", row => row.ReceivedAt)
            .JsonColumn("content", row => row.Content));
        map.Table<QuarantinedItem>("quarantined_items", table => table
            .KeyColumn("device_id", row => row.DeviceId)
            .KeyColumn("message_id", row => row.MessageId)
            .KeyColumn("item_index", row => row.ItemIndex)
            .NullableColumn("seq", row => row.Seq)
            .Column("received_at", row => row.ReceivedAt)
            .Column("reason", row => row.Reason)
            .Column("content", row => row.Content));
    }

    protected override void MapRelays(RelayMap relays) =>
        relays.Http<DeviceBatch, IDeviceGrain>(
            path: "/device/batch",
            current: DeviceBatchVersions.Current,
            key: message => message.Body.DeviceId,
            call: (grain, message) => grain.TakeBatchAsync(message));
}
