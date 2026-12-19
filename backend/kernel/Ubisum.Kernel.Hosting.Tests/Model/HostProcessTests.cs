using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>The host's process (Kernel spec 4.11; 5.9 item 5): one identity per capability, one start number.</summary>
public sealed class HostProcessTests
{
    [Fact]
    public void Each_capabilitys_connections_carry_the_process_start_number_and_replica()
    {
        var configuration = new ConfigurationBuilder()
            .AddInMemoryCollection(new Dictionary<string, string?>
            {
                [GenerationSettings.Stamp] = "20261216T0700000000000Z",
                [GenerationSettings.Revision] = "core--g1",
                [GenerationSettings.PlatformRevision] = "core--g1",
                [GenerationSettings.AppVersion] = "1.0.0",
            })
            .Build();

        var process = HostProcess.Read(configuration, "machine-7", startNumber: 0x2a);

        Assert.Equal("incident:0000002a:machine-7", process.IdentityOn("incident").Value);
        Assert.Equal("device-connectivity:0000002a:machine-7", process.IdentityOn("device-connectivity").Value);
        Assert.Equal(GenerationStamp.Parse("20261216T0700000000000Z"), process.Generation.Stamp);
    }
}
