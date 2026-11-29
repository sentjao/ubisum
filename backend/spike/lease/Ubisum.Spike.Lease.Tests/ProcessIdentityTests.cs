using System.Text;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>The process's identity in every connection's Application Name (Kernel spec 4.11, the reaper, item 4; 5.9 item 5).</summary>
public class ProcessIdentityTests
{
    [Fact]
    public void ItIsTheCapabilityTheStartNumberInEightHexAndTheReplicasName() =>
        Assert.Equal(
            "incidents:0a1b2c3d:ubisum-core--g20261129-646779b4c5-bhc2v",
            ProcessIdentity.Of("incidents", 0x0a1b2c3d, "ubisum-core--g20261129-646779b4c5-bhc2v").Value);

    [Fact]
    public void TwoStartsOfOneReplicaGetTwoIdentities() =>
        Assert.NotEqual(ProcessIdentity.Of("lease", 1, "A1").Value, ProcessIdentity.Of("lease", 2, "A1").Value);

    [Fact]
    public void ALongReplicaNameIsCutTo63BytesAndTheUniquePartStays()
    {
        var identity = ProcessIdentity.Of("incidents", 0xffffffff, "ubisum-core--g20261129t074300123z-646779b4c5-bhc2v-and-more");

        Assert.Equal(ProcessIdentity.MaxBytes, Encoding.ASCII.GetByteCount(identity.Value));
        Assert.StartsWith("incidents:ffffffff:ubisum-core--", identity.Value, StringComparison.Ordinal);
    }

    [Fact]
    public void ANameThatIsNotPrintableAsciiIsRefused() =>
        Assert.Throws<ArgumentException>(() => ProcessIdentity.Of("lease", 1, "Б1"));

    [Theory]
    [InlineData("lease:0a1b2c3d:A1", "A1")]
    [InlineData("lease:0a1b2c3d:A1-again", "A1-again")]
    [InlineData("pgAdmin", "pgAdmin")]
    public void TheReplicasNameIsTheThirdPart(string applicationName, string replica) =>
        Assert.Equal(replica, ProcessIdentity.ReplicaNameIn(applicationName));
}
