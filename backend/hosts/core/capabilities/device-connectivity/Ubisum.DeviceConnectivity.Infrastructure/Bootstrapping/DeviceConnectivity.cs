using Ubisum.Kernel.Relays;
using Ubisum.Kernel.Storage;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Device connectivity, as it joins a host (Kernel spec 1.9): <c>builder.AddCapability&lt;DeviceConnectivity&gt;()</c>.
/// </summary>
public sealed class DeviceConnectivity : GrainCapability<IDeviceConnectivityStore>
{
    /// <summary>No tables yet: the first holds the processed item numbers, with the device grain (plan row 1.24).</summary>
    protected override void Storage(StorageMap map)
    {
    }

    /// <summary>No links yet: the first is the device batch's, with the device grain (plan row 1.24).</summary>
    protected override void MapRelays(RelayMap relays)
    {
    }
}
