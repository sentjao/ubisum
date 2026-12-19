namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>A capability's name is its marker's (Kernel spec 1.9, 5.6 item 1).</summary>
public sealed class CapabilityTests
{
    [Fact]
    public void The_name_is_the_markers()
    {
        Assert.Equal("device-connectivity", new DeviceConnectivity().Name);
        Assert.Equal("incident", new Incident().Name);
    }
}
