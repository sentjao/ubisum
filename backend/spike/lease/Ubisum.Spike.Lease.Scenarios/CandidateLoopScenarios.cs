using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The candidate loop, the replica's action table and the activation (Kernel spec 4.11, the lease, items 3-5;
/// 13.10, spike 57; steps 5-9 by hand, 27.-28.11).
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class CandidateLoopScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task TheFirstStartActivatesItsGenerationAndOpensTheGate()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);

        Bounds.InOrder(
            await a1.ReportsAsync(LeadsTheFirstActivation),
            await a1.ReportsAsync(RecordedActivating),
            await a1.ReportsAsync(RecordedActive),
            await a1.ReportsAsync(GateOpened));

        var row = await database.RowOfAsync(Generation.A);
        Assert.Equal("Active", row.State);
        Assert.NotNull(row.FirstActivatingAt);
        Assert.NotNull(row.ActiveAt);
        Assert.Equal("ShareLock", (await database.LeaseHoldersAsync())["A1"]);
    }

    [Fact]
    public async Task TwoSimultaneousFirstStartsOneLeadsTheOtherIsAdmittedAfterActive()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 2);
        var b2 = scene.Start("B2", Generation.B, postLeaseStepsSeconds: 2);
        await b1.ReportsAsync(GateOpened);
        await b2.ReportsAsync(GateOpened);

        var reports = scene.Timeline.Reports;
        var leader = Assert.Single(reports, report => report.Kind == LeadsTheFirstActivation).Replica;
        var active = Assert.Single(reports, report => report.Kind == RecordedActive);
        Assert.Equal(leader, active.Replica);
        var other = leader == b1.Name ? b2 : b1;
        Bounds.InOrder(active, await other.ReportsAsync(AdmittedByTheSharedTry));

        var holders = await database.LeaseHoldersAsync();
        Assert.Equal(("ShareLock", "ShareLock"), (holders["B1"], holders["B2"]));
    }

    [Fact]
    public async Task ARestartedReplicaOfTheActiveGenerationIsAdmittedByTheExclusiveTry()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        Assert.Equal(ReplicaExit.Stopped, await a1.StopAsync());

        var again = scene.Start("A1-again", Generation.A);
        await again.ReportsAsync(AdmittedByTheExclusiveTry);
        await again.ReportsAsync(GateOpened);

        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == again.Name && Bounds.IsLeading(report.Kind));
        Assert.Equal("ShareLock", (await database.LeaseHoldersAsync())[again.Name]);
    }

    [Fact]
    public async Task ReplicasOfOneGenerationAreInsideTogether()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);

        var a2 = scene.Start("A2", Generation.A);
        await a2.ReportsAsync(AdmittedByTheSharedTry);
        await a2.ReportsAsync(GateOpened);

        var holders = await database.LeaseHoldersAsync();
        Assert.Equal(("ShareLock", "ShareLock"), (holders["A1"], holders["A2"]));
    }

    [Fact]
    public async Task TheNextGenerationLeadsOnlyAfterTheLastOldReplicaLeaves()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var a2 = scene.Start("A2", Generation.A);
        await a2.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(Waits);

        await a1.StopAsync();
        await scene.Timeline.AssertNothingDuringAsync(
            report => report.Replica == b1.Name && Bounds.IsLeading(report.Kind),
            TimeSpan.FromSeconds(1.5),
            "B1 leads while A2 still holds the shared lock");

        var lastLeaves = DateTimeOffset.Now;
        await a2.StopAsync();
        Bounds.Within(lastLeaves, await b1.ReportsAsync(LeadsTheTakeover), Bounds.Takeover);
        await b1.ReportsAsync(GateOpened);

        Assert.Equal("Superseded", (await database.RowOfAsync(Generation.A)).State);
        Assert.Equal("Active", (await database.RowOfAsync(Generation.B)).State);
    }

    [Fact]
    public async Task BothReplicasOfTheNextGenerationWaitOneLeadsTheOtherIsKeptOutUntilActive()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 2);
        var b2 = scene.Start("B2", Generation.B, postLeaseStepsSeconds: 2);
        await b1.ReportsAsync(Waits);
        await b2.ReportsAsync(Waits);

        var aLeaves = DateTimeOffset.Now;
        await a1.StopAsync();
        await b1.ReportsAsync(GateOpened);
        await b2.ReportsAsync(GateOpened);

        var reports = scene.Timeline.Reports;
        var leads = Assert.Single(reports, report => report.Kind == LeadsTheTakeover);
        Bounds.Within(aLeaves, leads, Bounds.Takeover);
        var active = Assert.Single(reports, report => report.Kind == RecordedActive && report.Replica != a1.Name);
        Assert.Equal(leads.Replica, active.Replica);
        var follower = leads.Replica == b1.Name ? b2 : b1;
        Bounds.InOrder(
            await follower.ReportsAfterAsync(KeptOutByALeader, aLeaves),
            active,
            await follower.ReportsAfterAsync(AdmittedByTheSharedTry, aLeaves));

        var holders = await database.LeaseHoldersAsync();
        Assert.Equal(("ShareLock", "ShareLock"), (holders["B1"], holders["B2"]));
    }

    [Fact]
    public async Task TheLeaderKilledMidStepsIsReplacedByItsGenerationsNextReplicaWhichRunsTheStepsAgain()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 30);
        await b1.ReportsAsync(RecordedActivating);
        var firstActivating = (await database.RowOfAsync(Generation.B)).FirstActivatingAt;
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(KeptOutByALeader);

        var killed = DateTimeOffset.Now;
        Assert.Equal(ReplicaExit.Killed, await b1.KillAsync());
        Bounds.Within(killed, await b2.ReportsAsync(LeadsAgain), Bounds.Takeover);
        await b2.ReportsAsync(RecordedActive);
        await b2.ReportsAsync(GateOpened);

        var row = await database.RowOfAsync(Generation.B);
        Assert.Equal(("Active", firstActivating), (row.State, row.FirstActivatingAt));
        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == b1.Name && report.Kind == RecordedActive);
    }

    [Fact]
    public async Task ADeadAdmittedReplicaDisturbsNobody()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(GateOpened);
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(GateOpened);

        var killed = DateTimeOffset.Now;
        Assert.Equal(ReplicaExit.Killed, await b2.KillAsync());
        await b1.ReportsAfterAsync(HeartbeatHeld, killed);

        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == b1.Name && report.Kind == LeaseLost);
        var holder = Assert.Single(await database.LeaseHoldersAsync());
        Assert.Equal(("B1", "ShareLock"), (holder.Key, holder.Value));
    }

    [Fact]
    public async Task ANewerGenerationWinsAndTheOlderCandidateEndsStale()
    {
        // 13.10 "the same with C winning -> B ends stale", made deterministic: B is held at the spike's barrier
        // before its first shared try while A leaves and C takes over (by hand, 28.11, C won the race by chance).
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var c1 = scene.Start("C1", Generation.C);
        await c1.ReportsAsync(Waits);
        var b1 = scene.Start("B1", Generation.B, pauseBeforeSharedTrySeconds: 6);
        await b1.NotesAsync("round 1: BARRIER");

        await a1.StopAsync();
        await c1.ReportsAsync(LeadsTheTakeover);
        var cActive = await c1.ReportsAsync(RecordedActive);
        Bounds.InOrder(cActive, await b1.ReportsAsync(Stale));

        Assert.Equal("Superseded", (await database.RowOfAsync(Generation.A)).State);
        Assert.Equal("Registered", (await database.RowOfAsync(Generation.B)).State);
        Assert.Equal("Active", (await database.RowOfAsync(Generation.C)).State);
        var holder = Assert.Single(await database.LeaseHoldersAsync());
        Assert.Equal(("C1", "ShareLock"), (holder.Key, holder.Value));
    }

    [Fact]
    public async Task AFrozenOldReplicaEndsStaleAcrossATakeover()
    {
        // 13.10 "every decision on what is read under a lock - a barrier just before an old replica's shared try
        // across a takeover -> it ends stale" (by hand, 28.11, step 9).
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(Waits);
        var a2 = scene.Start("A2", Generation.A, pauseBeforeSharedTrySeconds: 6);
        var barrier = await a2.NotesAsync("round 1: BARRIER");
        Assert.Contains($"current = {Generation.A.Stamp} Active", barrier.Text, StringComparison.Ordinal);

        await a1.StopAsync();
        await b1.ReportsAsync(LeadsTheTakeover);
        var bActive = await b1.ReportsAsync(RecordedActive);
        Bounds.InOrder(bActive, await a2.ReportsAsync(Stale));

        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == a2.Name && report.Kind == GateOpened);
        Assert.Equal("Superseded", (await database.RowOfAsync(Generation.A)).State);
        Assert.Equal("Active", (await database.RowOfAsync(Generation.B)).State);
    }
}
