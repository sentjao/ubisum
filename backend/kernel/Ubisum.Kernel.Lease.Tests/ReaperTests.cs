using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The reaper's frozen things and its pure comparison (Kernel spec 4.11, "The reaper", items 3 and 6). A tripwire's
/// failure is not a bug to fix in the test: it says that a frozen thing was changed, and what to do instead.
/// </summary>
public sealed class ReaperTests
{
    private static readonly string Body = Reaper.BodyOf(Reaper.Text);

    private static CatalogFunction Ours() => new(Reaper.Arguments, Reaper.Result, "plpgsql", SecurityDefiner: false, Body);

    [Fact]
    public void The_functions_text_is_frozen()
    {
        var hash = Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(Reaper.Text)));

        Assert.True(
            hash == "8e919b8b3646608ab1d6e59fef0c7714deaa13813c17ba8d94790a73c5749e38",
            $"terminate_silent_lease_holders.sql changed (SHA-256 {hash}). It is frozen: the roles step compares its body " +
            "byte by byte with the function every running version calls. Restore it (a diff tool shows the change, a space " +
            $"included), or create {Reaper.Function}_v2 beside it (Kernel spec 4.11, the reaper, item 6).");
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

        Assert.Contains($"AND l.classid = {high}\n           AND l.objid = {low}\n           AND l.objsubid = 1\n", Body, StringComparison.Ordinal);
    }

    [Fact]
    public void No_int_key_widened_to_bigint_meets_the_Kernels() =>
        Assert.All(
            new[] { AdvisoryLockKeys.Lease, AdvisoryLockKeys.Migration },
            key => Assert.True(key > int.MaxValue, $"{key:X}: its high word must be neither 0 nor 0xFFFFFFFF"));

    [Fact]
    public void Exactly_ours_is_no_difference() => Assert.Null(Reaper.FindDifference(Ours(), Body));

    [Fact]
    public void One_space_in_the_body_is_a_difference() =>
        Assert.Equal(
            "its body differs from the Kernel's text",
            Reaper.FindDifference(Ours() with { Body = Body.Replace("\nBEGIN\n", "\nBEGIN \n", StringComparison.Ordinal) }, Body));

    [Fact]
    public void Security_definer_is_a_difference() =>
        Assert.Equal("it is SECURITY DEFINER, not SECURITY INVOKER", Reaper.FindDifference(Ours() with { SecurityDefiner = true }, Body));

    [Fact]
    public void Other_argument_names_are_a_difference() =>
        Assert.StartsWith(
            "its arguments are (s interval, m text)",
            Reaper.FindDifference(Ours() with { Arguments = "s interval, m text" }, Body),
            StringComparison.Ordinal);

    [Fact]
    public void Another_result_or_language_is_a_difference()
    {
        Assert.StartsWith("it returns SETOF record", Reaper.FindDifference(Ours() with { Result = "SETOF record" }, Body), StringComparison.Ordinal);
        Assert.StartsWith("its language is sql", Reaper.FindDifference(Ours() with { Language = "sql" }, Body), StringComparison.Ordinal);
    }

    [Fact]
    public void The_body_is_what_lies_between_the_two_body_quotes()
    {
        Assert.StartsWith("\nDECLARE\n", Body, StringComparison.Ordinal);
        Assert.EndsWith("\nEND\n", Body, StringComparison.Ordinal);
        Assert.Throws<InvalidOperationException>(() => Reaper.BodyOf("CREATE FUNCTION f() AS 'x'"));
    }

    [Fact]
    public void The_text_has_no_carriage_return() => Assert.DoesNotContain('\r', Reaper.Text);

    [Fact]
    public void The_function_refuses_a_DDL_role() =>
        Assert.Throws<ArgumentException>(() => new ReaperFunction(PgRole.Create("incident", RoleType.DdlRole)));
}
