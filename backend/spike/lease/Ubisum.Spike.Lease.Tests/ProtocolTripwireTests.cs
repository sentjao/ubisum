using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// Tripwires on what is frozen like the wire (Kernel spec 4.11, "The reaper", items 3 and 6): a failure here is not
/// a bug to fix in the test - it says that a frozen thing was changed, and what to do instead.
/// </summary>
public class ProtocolTripwireTests
{
    private const string FrozenReaperTextSha256 = "278a6a5e538fa5607ed0fcef9a5b3c5bb552fe09e57eb86c889c627d29aa0580";

    [Fact]
    public void TheHeartbeatsIntervalIsTwoSeconds() =>
        Assert.True(
            Heartbeat.Interval == TimeSpan.FromSeconds(2),
            "Heartbeat.Interval is a constant of the protocol on the lease's key: the reaper's threshold is five of it, " +
            "in every running version. Raising it can let an older version's reaper end living holders (4.11, the reaper, " +
            "item 8) - a change of the protocol, decided in the spec first.");

    [Fact]
    public void TheReapersThresholdIsTenSecondsFiveHeartbeats()
    {
        Assert.True(
            Reaper.Silence == TimeSpan.FromSeconds(10),
            "Reaper.Silence is a constant of the protocol on the lease's key (the author, 29.11: \"we consider 5 heartbeats " +
            "as silence, which is 10 sec\") - a change of the protocol, decided in the spec first.");
        Assert.Equal(5, Reaper.Silence / Heartbeat.Interval);
    }

    [Fact]
    public void TheReapersFunctionTextIsFrozen() =>
        Assert.True(
            Sha256(RolesStep.ReaperText()) == FrozenReaperTextSha256,
            $"sql/terminate_silent_lease_holders.sql changed (SHA-256 {Sha256(RolesStep.ReaperText())}). It is frozen: the " +
            "roles step compares its body byte by byte with the function every running version calls. Restore it " +
            "(a diff tool shows the change, a space included) - or create kernel.terminate_silent_lease_holders_v2 " +
            "beside it (4.11, the reaper, item 6).");

    private static string Sha256(string text) => Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(text)));
}
