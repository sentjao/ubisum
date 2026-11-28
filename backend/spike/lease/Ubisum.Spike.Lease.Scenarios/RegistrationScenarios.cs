using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The registration at start (Kernel spec 4.11, "The generation", item 4; 13.10 "a revision copied by hand",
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
