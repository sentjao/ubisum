using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The stamp orders generations (Kernel spec 4.11, "The generation"; 13.10 "the stamp's order - ... a rollback
/// (the old image, a new stamp) becoming current"). Group 2 of the automated scenarios.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class StampOrderScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task ARollbackWithANewerStampBecomesCurrentLikeAnyNewerGeneration()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(Waits);
        await a1.StopAsync();
        await b1.ReportsAsync(GateOpened);

        // The rollback: A's image 1.0 deployed again through the same Bicep - a new stamp, newer than B's.
        var rollback = scene.Start("R1", Generation.RollbackToA);
        await rollback.ReportsAsync(Registered);
        await rollback.ReportsAsync(Waits);

        var bLeaves = DateTimeOffset.Now;
        await b1.StopAsync();
        Bounds.Within(bLeaves, await rollback.ReportsAsync(LeadsTheTakeover), Bounds.Takeover);
        await rollback.ReportsAsync(GateOpened);

        Assert.Equal("Superseded", (await database.RowOfAsync(Generation.A)).State);
        Assert.Equal("Superseded", (await database.RowOfAsync(Generation.B)).State);
        var current = await database.RowOfAsync(Generation.RollbackToA);
        Assert.Equal(("Active", "core--g4", "1.0"), (current.State, current.Revision, current.AppVersion));
    }
}
