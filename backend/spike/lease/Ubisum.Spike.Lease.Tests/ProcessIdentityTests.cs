using System.Text;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>The process's identity in every connection's Application Name (Kernel spec 4.11, the reaper, item 4; 5.9 item 5).</summary>
public class ProcessIdentityTests
{
    [Fact]
    public void ItIsTheCapabilityEightHexChosenAtTheStartAndTheReplicasName()
    {
        var identity = ProcessIdentity.Start("incidents", "ubisum-core--g20261129-646779b4c5-bhc2v");

        Assert.Matches("^incidents:[0-9a-f]{8}:ubisum-core--g20261129-646779b4c5-bhc2v$", identity.Value);
    }

    [Fact]
    public void TwoStartsOfOneReplicaGetTwoIdentities() =>
        Assert.NotEqual(ProcessIdentity.Start("lease", "A1").Value, ProcessIdentity.Start("lease", "A1").Value);

    [Fact]
    public void ALongReplicaNameIsCutTo63BytesAndTheUniquePartStays()
    {
        var identity = ProcessIdentity.Start("incidents", "ubisum-core--g20261129t074300123z-646779b4c5-bhc2v-and-more");

        Assert.Equal(ProcessIdentity.MaxBytes, Encoding.ASCII.GetByteCount(identity.Value));
        Assert.Matches("^incidents:[0-9a-f]{8}:ubisum-core--", identity.Value);
    }

    [Fact]
    public void ANameThatIsNotPrintableAsciiIsRefused() =>
        Assert.Throws<ArgumentException>(() => ProcessIdentity.Start("lease", "Б1"));

    [Theory]
    [InlineData("lease:0a1b2c3d:A1", "A1")]
    [InlineData("lease:0a1b2c3d:A1-again", "A1-again")]
    [InlineData("pgAdmin", "pgAdmin")]
    public void TheReplicasNameIsTheThirdPart(string applicationName, string replica) =>
        Assert.Equal(replica, ProcessIdentity.ReplicaNameIn(applicationName));
}
