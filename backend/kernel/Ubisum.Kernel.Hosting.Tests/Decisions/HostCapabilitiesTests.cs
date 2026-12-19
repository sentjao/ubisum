namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>Which capability a host refuses to add (Kernel spec 1.9).</summary>
public sealed class HostCapabilitiesTests
{
    [Fact]
    public void The_first_capability_is_added() =>
        Assert.Null(HostCapabilities.FindRefusal([], new Incident()));

    [Fact]
    public void Capabilities_of_other_names_are_added() =>
        Assert.Null(HostCapabilities.FindRefusal([new DeviceConnectivity()], new Incident()));

    [Fact]
    public void The_same_capability_twice_is_refused()
    {
        var refusal = HostCapabilities.FindRefusal([new DeviceConnectivity(), new Incident()], new Incident());

        Assert.Equal("The capability Incident is added twice: a host adds each capability once (Kernel spec 1.9)", refusal);
    }

    [Fact]
    public void Two_capabilities_of_one_name_are_refused()
    {
        var refusal = HostCapabilities.FindRefusal([new Incident()], new SecondIncident());

        Assert.StartsWith(
            "The capabilities Incident and SecondIncident have one name, \"incident\", which their markers declare",
            refusal,
            StringComparison.Ordinal);
    }

    [Fact]
    public void Two_capabilities_that_name_one_marker_are_refused_by_its_name()
    {
        var refusal = HostCapabilities.FindRefusal([new Incident()], new IncidentCopy());

        Assert.StartsWith(
            "The capabilities Incident and IncidentCopy have one name, \"incident\"",
            refusal,
            StringComparison.Ordinal);
    }
}
