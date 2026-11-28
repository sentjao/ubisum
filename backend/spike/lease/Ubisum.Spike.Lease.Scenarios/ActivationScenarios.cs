using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// `Activating` / `Active` (Kernel spec 4.11, the lease, item 4; 13.10 "the leader killed just after Activating,
/// in the middle of each post-lease step, just before Active -> a second replica never processes before Active,
/// the next replica runs the steps again and records it"; "two replicas recovering one Activating at once -> one
/// leads, the other is admitted after Active"). Group 2 of the automated scenarios.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class ActivationScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task TheLeaderKilledJustAfterActivatingIsReplacedAndItsReplicaRunsEveryStep()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var barrier = new HeldBarrier(ActivationBarrier.AfterActivating);
        var b1 = scene.Start("B1", Generation.B, atBarrier: barrier.Hook);
        await barrier.ReachedAsync();
        var firstActivating = (await database.RowOfAsync(Generation.B)).FirstActivatingAt;
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(KeptOutByALeader);

        var killed = DateTimeOffset.Now;
        Assert.Equal(ReplicaExit.Killed, await b1.KillAsync());
        Bounds.Within(killed, await b2.ReportsAsync(LeadsAgain), Bounds.Takeover);
        Bounds.InOrder(
            await b2.ReportsAsync(RecordedActivating),
            await b2.NotesAsync("post-lease steps: 1/1 s"),
            await b2.ReportsAsync(RecordedActive),
            await b2.ReportsAsync(GateOpened));

        var b1Reports = scene.Timeline.Reports.Where(report => report.Replica == b1.Name).ToList();
        Assert.DoesNotContain(b1Reports, report => report.Text.StartsWith("post-lease steps", StringComparison.Ordinal));
        Assert.DoesNotContain(b1Reports, report => report.Kind == RecordedActive);
        var row = await database.RowOfAsync(Generation.B);
        Assert.Equal(("Active", firstActivating), (row.State, row.FirstActivatingAt));
    }

    [Fact]
    public async Task TheLeaderKilledJustBeforeActiveIsReplacedAndItsReplicaRunsEveryStepAgain()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var barrier = new HeldBarrier(ActivationBarrier.BeforeActive);
        var b1 = scene.Start("B1", Generation.B, atBarrier: barrier.Hook);
        await barrier.ReachedAsync();
        await b1.NotesAsync("post-lease steps: 1/1 s");
        var row = await database.RowOfAsync(Generation.B);
        Assert.Equal("Activating", row.State);
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(KeptOutByALeader);

        var killed = DateTimeOffset.Now;
        Assert.Equal(ReplicaExit.Killed, await b1.KillAsync());
        Bounds.Within(killed, await b2.ReportsAsync(LeadsAgain), Bounds.Takeover);
        Bounds.InOrder(
            await b2.NotesAsync("post-lease steps: 1/1 s"),
            await b2.ReportsAsync(RecordedActive),
            await b2.ReportsAsync(GateOpened));

        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == b1.Name && report.Kind == RecordedActive);
        var after = await database.RowOfAsync(Generation.B);
        Assert.Equal(("Active", row.FirstActivatingAt), (after.State, after.FirstActivatingAt));
    }

    [Fact]
    public async Task TwoReplicasRecoveringOneActivatingAtOnceOneLeadsTheOtherIsAdmittedAfterActive()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 30);
        await b1.ReportsAsync(RecordedActivating);
        var b2 = scene.Start("B2", Generation.B, postLeaseStepsSeconds: 2);
        var b3 = scene.Start("B3", Generation.B, postLeaseStepsSeconds: 2);
        await b2.ReportsAsync(KeptOutByALeader);
        await b3.ReportsAsync(KeptOutByALeader);

        var killed = DateTimeOffset.Now;
        Assert.Equal(ReplicaExit.Killed, await b1.KillAsync());
        await b2.ReportsAsync(GateOpened);
        await b3.ReportsAsync(GateOpened);

        var reports = scene.Timeline.Reports;
        var again = Assert.Single(reports, report => report.Kind == LeadsAgain);
        Bounds.Within(killed, again, Bounds.Takeover);
        var active = Assert.Single(reports, report => report.Kind == RecordedActive);
        Assert.Equal(again.Replica, active.Replica);
        var follower = again.Replica == b2.Name ? b3 : b2;
        Bounds.InOrder(active, await follower.ReportsAfterAsync(AdmittedByTheSharedTry, killed));

        var holders = await database.LeaseHoldersAsync();
        Assert.Equal(("ShareLock", "ShareLock"), (holders["B2"], holders["B3"]));
        Assert.DoesNotContain("B1", holders.Keys);
    }
}
