using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The reaper's frozen things (Kernel spec 4.11, "The reaper", items 3 and 6). A tripwire's
/// failure is not a bug to fix in the test: it says that a frozen thing was changed, and what to do instead.
/// </summary>
public sealed class ReaperTests
{
    [Fact]
    public void The_functions_text_is_frozen()
    {
        var hash = Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(Reaper.Text)));

        Assert.True(
            hash == "37399059b4afecba6f73bc4cde90fc75e165bdfcd1f064c252c3adaabd969566",
            $"terminate_silent_lease_holders.sql changed (SHA-256 {hash}). It is frozen: never edited - every running " +
            "version calls the function the database holds, and the roles step leaves a present one as it is. Restore it (a " +
            $"diff tool shows the change, a space included), or create {Reaper.Function}_v2 beside it (Kernel spec 4.11, the " +
            "reaper, item 6; the author, 15.12).");
    }

    [Fact]
    public void The_threshold_is_ten_seconds_five_heartbeats() =>
        Assert.True(
            Reaper.Silence == TimeSpan.FromSeconds(10),
            "Reaper.Silence is a constant of the protocol on the lease's key (the author, 29.11: \"we consider 5 heartbeats " +
            "as silence, which is 10 sec\"): a change of the protocol, decided in the spec first.");

    [Fact]
    public void The_keys_are_frozen()
    {
        Assert.Equal(0x5542_4953_4C45_4153, AdvisoryLockKeys.Lease);       // "UBISLEAS" (the author, 15.12)
        Assert.Equal(0x5542_4953_4D49_4752, AdvisoryLockKeys.Migration);   // "UBISMIGR"
        Assert.Equal("UBISLEAS"u8.ToArray(), BitConverter.GetBytes(AdvisoryLockKeys.Lease).Reverse());
        Assert.Equal("UBISMIGR"u8.ToArray(), BitConverter.GetBytes(AdvisoryLockKeys.Migration).Reverse());
    }

    [Fact]
    public void The_functions_SQL_holds_the_leases_key_as_pg_locks_shows_it()
    {
        var high = (uint)(AdvisoryLockKeys.Lease >> 32);
        var low = unchecked((uint)AdvisoryLockKeys.Lease);

        Assert.Contains($"AND l.classid = {high}\n           AND l.objid = {low}\n           AND l.objsubid = 1\n", Reaper.Text, StringComparison.Ordinal);
    }

    [Fact]
    public void No_int_key_widened_to_bigint_meets_the_Kernels() =>
        Assert.All(
            new[] { AdvisoryLockKeys.Lease, AdvisoryLockKeys.Migration },
            key => Assert.True(key > int.MaxValue, $"{key:X}: its high word must be neither 0 nor 0xFFFFFFFF"));

    [Fact]
    public void The_text_has_no_carriage_return() => Assert.DoesNotContain('\r', Reaper.Text);

    [Fact]
    public void The_function_refuses_a_DDL_role() =>
        Assert.Throws<ArgumentException>(() => new ReaperFunction(PgRole.Create("incident", RoleType.DdlRole)));
}
