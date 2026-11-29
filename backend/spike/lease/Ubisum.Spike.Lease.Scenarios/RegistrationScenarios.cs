using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The start's checks (Kernel spec 4.11, "The generation", items 2 and 4; 13.10 "a revision copied by hand",
/// "an old revision activated again"; spike 57, step 4).
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class RegistrationScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task AStampRegisteredToAnotherRevisionRefusesTheStartAndChangesNothing()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);

        var copy = scene.Start("X1", Generation.A with { Revision = "core--copy" });
        await copy.ReportsAsync(StartRefused);

        Assert.Equal(ReplicaExit.StartRefused, await copy.ExitsAsync());
        var row = Assert.Single(await database.HistoryAsync());
        Assert.Equal(("core--g1", "Active"), (row.Revision, row.State));
    }

    [Fact]
    public async Task ARevisionCopiedByHandStartingFirstFailsHavingRegisteredNothingAndTheIntendedOneBecomesReady()
    {
        // The portal's "Create new revision" or az containerapp revision copy: our Bicep's KERNEL_GENERATION and
        // KERNEL_REVISION copied, the platform's own random suffix (4.11, "The generation", item 2; 13.10).
        await using var scene = await Scene.BeginAsync(database, output);
        var copy = scene.Start("X1", Generation.A, platformRevision: "core--x7k2p9q");
        await copy.ReportsAsync(StartRefused);

        Assert.Equal(ReplicaExit.StartRefused, await copy.ExitsAsync());
        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == "X1" && report.Kind == SessionOpened);
        Assert.Empty(await database.HistoryAsync());

        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var row = Assert.Single(await database.HistoryAsync());
        Assert.Equal(("core--g1", "Active"), (row.Revision, row.State));
    }

    [Fact]
    public async Task ARevisionCopiedByHandStartingAfterTheIntendedOneFailsAndChangesNothing()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var before = await database.HistoryAsync();

        var copy = scene.Start("X1", Generation.A, platformRevision: "core--x7k2p9q");
        await copy.ReportsAsync(StartRefused);

        Assert.Equal(ReplicaExit.StartRefused, await copy.ExitsAsync());
        Assert.Equal(before, await database.HistoryAsync());
        Assert.Equal("ShareLock", (await database.LeaseHoldersAsync())["A1"]);
    }

    [Fact]
    public async Task AnOlderStampRefusesTheStartAndKeepsItsRegisteredRow()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);

        var old = scene.Start("OLD1", Generation.Old);
        await old.ReportsAsync(StartRefused);

        Assert.Equal(ReplicaExit.StartRefused, await old.ExitsAsync());
        Assert.Equal("Registered", (await database.RowOfAsync(Generation.Old)).State);
        Assert.Equal("Active", (await database.RowOfAsync(Generation.A)).State);
    }
}
