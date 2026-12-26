using Ubisum.Kernel.Storage;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Device connectivity's own store (Kernel spec 5.6). The name is also its database's, its roles' and its
/// configuration section's: <c>ubisum_device_connectivity</c>, <c>Capabilities:device_connectivity</c>.
/// </summary>
public interface IDeviceConnectivityStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "device-connectivity";
}
