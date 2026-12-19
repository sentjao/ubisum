using System.Text;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The process's identity in every connection's Application Name (Kernel spec 4.11, the reaper, item 4; 5.9 item 5).</summary>
public sealed class ProcessIdentityTests
{
    [Fact]
    public void It_is_the_capability_the_start_number_in_eight_hex_and_the_replicas_name() =>
        Assert.Equal(
            "incident:0a1b2c3d:ubisum-core--g20261129-646779b4c5-bhc2v",
            ProcessIdentity.Of("incident", 0x0a1b2c3d, "ubisum-core--g20261129-646779b4c5-bhc2v").Value);

    [Fact]
    public void Two_starts_of_one_replica_get_two_identities() =>
        Assert.NotEqual(ProcessIdentity.Of("incident", 1, "A1"), ProcessIdentity.Of("incident", 2, "A1"));

    [Fact]
    public void A_long_replica_name_is_cut_to_63_bytes_and_the_unique_part_stays()
    {
        var identity = ProcessIdentity.Of("incident", 0xffffffff, "ubisum-core--g20261129t074300123z-646779b4c5-bhc2v-and-more");

        Assert.Equal(ProcessIdentity.MaxBytes, Encoding.ASCII.GetByteCount(identity.Value));
        Assert.StartsWith("incident:ffffffff:ubisum-core--", identity.Value, StringComparison.Ordinal);
    }

    [Theory]
    [InlineData("Б1")]
    [InlineData("A\t1")]
    public void A_name_that_is_not_printable_ASCII_is_refused(string replica) =>
        Assert.Throws<ArgumentException>(() => ProcessIdentity.Of("incident", 1, replica));
}
