namespace Ubisum.Spike.Lease.Tests;

/// <summary>The registration's decision at start (Kernel spec 4.11, "The generation", item 4) - a pure function.</summary>
public class RegistrationTests
{
    private static readonly Replica Me = new("B1", "20261127T1600000000000Z", "core--g2", "1.1");

    [Fact]
    public void ItsOwnRowAndNoCurrentGenerationGoOn() =>
        Assert.Null(Registration.FindRefusal(Me, registeredRevision: "core--g2", current: null));

    [Fact]
    public void ItsOwnGenerationCurrentGoesOn() =>
        Assert.Null(Registration.FindRefusal(Me, "core--g2", new CurrentGeneration(Me.Stamp, "Active")));

    [Fact]
    public void ANewerStampCurrentGoesOn() =>
        Assert.Null(Registration.FindRefusal(Me, "core--g2", new CurrentGeneration("20261127T1500000000000Z", "Active")));

    [Fact]
    public void ItsStampRegisteredToAnotherRevisionIsRefused() =>
        Assert.Equal(
            "the stamp 20261127T1600000000000Z is registered to the revision core--g9, not to core--g2",
            Registration.FindRefusal(Me, "core--g9", current: null));

    [Fact]
    public void AStampOlderThanTheCurrentGenerationIsRefused() =>
        Assert.Equal(
            "the stamp 20261127T1600000000000Z is older than the current generation 20261127T1700000000000Z",
            Registration.FindRefusal(Me, "core--g2", new CurrentGeneration("20261127T1700000000000Z", "Activating")));
}
