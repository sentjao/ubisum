using Ubisum.DeviceConnectivity.Infrastructure;
using Ubisum.Kernel.Testing;

namespace Ubisum.Core.Host.Tests;

/// <summary>
/// The Kernel's architecture rules over the Core and all of its capabilities (Kernel spec 7.4).
/// </summary>
public sealed class ArchitectureTests
{
    [Fact]
    public void Only_the_relays_reach_a_grain_and_the_host_writes_their_lines() =>
        RelayRules.Check(typeof(Program).Assembly);

    [Fact]
    public void A_method_of_device_connectivitys_grains_takes_one_message() =>
        GrainRules.Check(typeof(IDeviceGrain).Assembly);
}
