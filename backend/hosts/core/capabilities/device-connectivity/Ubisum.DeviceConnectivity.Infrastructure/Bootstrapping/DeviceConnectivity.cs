using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel.Relays;
using Ubisum.Kernel.Storage;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Device connectivity, as it joins a host (Kernel spec 1.9): <c>builder.AddCapability&lt;DeviceConnectivity&gt;()</c>.
/// </summary>
public sealed class DeviceConnectivity : GrainCapability<IDeviceConnectivityStore>
{
    protected override void Storage(StorageMap map) =>
        map.Table<DeviceRanges>("processed_ranges", table => table
            .KeyColumn("device_id", row => row.DeviceId)
            .Column("ranges", row => row.Ranges));

    protected override void MapRelays(RelayMap relays) =>
        relays.Http<DeviceBatch, IDeviceGrain>(
            path: "/device/batch",
            current: DeviceBatchVersions.Current,
            key: message => message.Body.DeviceId,
            call: (grain, message) => grain.TakeBatchAsync(message));
}
