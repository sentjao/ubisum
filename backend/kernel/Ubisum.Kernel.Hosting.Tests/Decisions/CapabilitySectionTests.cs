namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>A capability's section: its name with <c>-</c> written <c>_</c> (Kernel spec 1.9, 5.7).</summary>
public sealed class CapabilitySectionTests
{
    [Theory]
    [InlineData("incident", "incident")]
    [InlineData("device-connectivity", "device_connectivity")]
    [InlineData("a-b-c", "a_b_c")]
    public void The_key_writes_a_hyphen_as_an_underscore(string capability, string key) =>
        Assert.Equal(key, CapabilitySection.Key(capability));

    [Fact]
    public void The_database_section_lies_inside_the_capabilitys() =>
        Assert.Equal(
            "Capabilities:device_connectivity:Database",
            CapabilitySection.DatabasePath("device-connectivity"));
}
