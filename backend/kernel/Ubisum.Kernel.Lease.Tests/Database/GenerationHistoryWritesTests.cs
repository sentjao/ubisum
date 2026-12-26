using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The registration and the activation's writes of <c>kernel_generations</c> on PostgreSQL 18 (Kernel spec 4.11, "The
/// generation", items 3–4).
/// </summary>
public sealed class GenerationHistoryWritesTests(PostgreSqlServer server)
{
    private static CancellationToken Token => TestContext.Current.CancellationToken;

    [Fact]
    public async Task The_registration_inserts_its_row_Registered()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");

        await new GenerationHistory(a.Lease).RegisterAsync(TestReplica.GenerationOf(Stamps.Own), Token);

        Assert.Equal(
            [$"{Stamps.Own} core--g{Stamps.Own.ToString().ToLowerInvariant()} 1.0.0 Registered"],
            await RowsAsync(capability, "stamp || ' ' || revision || ' ' || app_version || ' ' || state"));
    }

    [Fact]
    public async Task A_repeated_registration_never_touches_an_Active_row()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var history = new GenerationHistory(a.Lease);
        var own = TestReplica.GenerationOf(Stamps.Own);
        await history.RegisterAsync(own, Token);
        await history.RecordActivatingAsync(Stamps.Own, Token);
        await history.RecordActiveAsync(Stamps.Own, Token);

        await history.RegisterAsync(own, Token);

        Assert.Equal(["Active"], await RowsAsync(capability, "state"));
    }

    [Fact]
    public async Task A_stamp_registered_to_another_revision_is_refused_and_its_row_kept()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var history = new GenerationHistory(a.Lease);
        var own = TestReplica.GenerationOf(Stamps.Own);
        await history.RegisterAsync(own, Token);

        var refused = await Assert.ThrowsAsync<StartRefusedException>(
            () => history.RegisterAsync(
                own with { Revision = "core--other", PlatformRevision = "core--other" },
                Token));

        Assert.StartsWith($"the stamp {Stamps.Own} is registered to the revision core--g", refused.Message);
        Assert.Equal(["Registered"], await RowsAsync(capability, "state"));
    }

    [Fact]
    public async Task A_stamp_older_than_the_current_generation_is_refused()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var history = new GenerationHistory(a.Lease);
        await history.RegisterAsync(TestReplica.GenerationOf(Stamps.Newer), Token);
        await history.RecordActivatingAsync(Stamps.Newer, Token);

        var refused = await Assert.ThrowsAsync<StartRefusedException>(
            () => history.RegisterAsync(TestReplica.GenerationOf(Stamps.Own), Token));

        Assert.Equal($"the stamp {Stamps.Own} is older than the current generation {Stamps.Newer}", refused.Message);
    }

    [Fact]
    public async Task Activating_supersedes_the_older_current_generation_and_keeps_its_first_time()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var history = new GenerationHistory(a.Lease);
        await history.RegisterAsync(TestReplica.GenerationOf(Stamps.Older), Token);
        await history.RecordActivatingAsync(Stamps.Older, Token);
        await history.RecordActiveAsync(Stamps.Older, Token);
        await history.RegisterAsync(TestReplica.GenerationOf(Stamps.Own), Token);

        await history.RecordActivatingAsync(Stamps.Own, Token);
        var first = await RowsAsync(capability, "coalesce(first_activating_at::text, '')", Stamps.Own);
        await history.RecordActivatingAsync(Stamps.Own, Token);

        Assert.Equal(
            [$"{Stamps.Older} Superseded", $"{Stamps.Own} Activating"],
            await RowsAsync(capability, "stamp || ' ' || state"));
        Assert.Equal(first, await RowsAsync(capability, "coalesce(first_activating_at::text, '')", Stamps.Own));
        Assert.NotEqual([""], first);
    }

    [Fact]
    public async Task Active_needs_its_own_row_Activating()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var history = new GenerationHistory(a.Lease);
        await history.RegisterAsync(TestReplica.GenerationOf(Stamps.Own), Token);

        var bug = await Assert.ThrowsAsync<InvalidOperationException>(
            () => history.RecordActiveAsync(Stamps.Own, Token));

        Assert.Equal("Activating -> Active: 0 rows changed, expected 1 - a bug", bug.Message);
    }

    private static async Task<List<string>> RowsAsync(
        TestCapability capability,
        string column,
        GenerationStamp? stamp = null)
    {
        await using var admin = await capability.OpenAsAdminAsync();
        var where = stamp is null ? "" : $"WHERE stamp = '{stamp}'";
        return await Sql.ColumnAsync(admin, $"SELECT {column} FROM kernel.kernel_generations {where} ORDER BY stamp");
    }
}
