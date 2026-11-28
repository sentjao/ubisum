using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The lease's heartbeat and the loss of only the lease's connection (Kernel spec 4.11, the lease, items 2 and 6;
/// 13.10; spike 57, step 10, scenarios 10a-10c by hand, 28.11). The session is killed from outside
/// (pg_terminate_backend); the replica's process lives on and must notice by itself.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class HeartbeatScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task AnAdmittedReplicasSessionKilledTheNextGenerationLeadsAtOnceAndTheReplicaExitsAtItsNextCheck()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(Waits);

        var killed = DateTimeOffset.Now;
        await database.TerminateSessionOfAsync("A1");
        var leads = await b1.ReportsAsync(LeadsTheTakeover);
        Bounds.Within(killed, leads, Bounds.Takeover);
        var lost = await a1.ReportsAsync(LeaseLost);
        Bounds.Within(killed, lost, Bounds.LeaseLostNoticed);
        Assert.Equal(ReplicaExit.LeaseLost, await a1.ExitsAsync());
        await b1.ReportsAsync(GateOpened);

        // The accepted window (4.11, the lease, item 6): B1 already the leader, A1 not yet aware.
        output.WriteLine($"the accepted window: {(lost.At - leads.At).TotalMilliseconds:0} ms");
    }

    [Fact]
    public async Task TheLeadersSessionKilledMidStepsItsStepsStopAtItsNextCheckAndItsReplicaLeadsAgain()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 30);
        await b1.ReportsAsync(RecordedActivating);
        var firstActivating = (await database.RowOfAsync(Generation.B)).FirstActivatingAt;
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(KeptOutByALeader);
        Assert.Contains("ExclusiveLock", (await b1.ReportsAsync(HeartbeatHeld)).Text, StringComparison.Ordinal);
        Assert.Equal("ExclusiveLock", (await database.LeaseHoldersAsync())["B1"]);

        var killed = DateTimeOffset.Now;
        await database.TerminateSessionOfAsync("B1");
        var again = await b2.ReportsAsync(LeadsAgain);
        Bounds.Within(killed, again, Bounds.Takeover);
        var lost = await b1.ReportsAsync(LeaseLost);
        Bounds.Within(killed, lost, Bounds.LeaseLostNoticed);
        Assert.Equal(ReplicaExit.LeaseLost, await b1.ExitsAsync());

        // The steps stop at once: no step of B1 after its heartbeat saw the loss (a step already finishing may
        // print within a few milliseconds of it).
        var noticed = await b1.NotesAsync("HEARTBEAT:");
        Assert.DoesNotContain(
            scene.Timeline.Reports,
            report => report.Replica == b1.Name
                && report.Text.StartsWith("post-lease steps", StringComparison.Ordinal)
                && report.At > noticed.At + TimeSpan.FromMilliseconds(100));

        await b2.ReportsAsync(RecordedActive);
        await b2.ReportsAsync(GateOpened);
        var row = await database.RowOfAsync(Generation.B);
        Assert.Equal(("Active", firstActivating), (row.State, row.FirstActivatingAt));

        // The second accepted window (item 6): two activations together, until the old leader's check.
        output.WriteLine($"two activations together: {(lost.At - again.At).TotalMilliseconds:0} ms");
    }

    [Fact]
    public async Task AnAdmittedReplicasSessionKilledBesideAnotherAdmittedOneLeavesTheOtherUndisturbed()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(GateOpened);
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(GateOpened);

        var killed = DateTimeOffset.Now;
        await database.TerminateSessionOfAsync("B1");
        var lost = await b1.ReportsAsync(LeaseLost);
        Bounds.Within(killed, lost, Bounds.LeaseLostNoticed);
        Assert.Equal(ReplicaExit.LeaseLost, await b1.ExitsAsync());
        await b2.ReportsAfterAsync(HeartbeatHeld, lost.At);

        Assert.DoesNotContain(scene.Timeline.Reports, report => report.Replica == b2.Name && report.Kind == LeaseLost);
        var holder = Assert.Single(await database.LeaseHoldersAsync());
        Assert.Equal(("B2", "ShareLock"), (holder.Key, holder.Value));
    }

    [Fact]
    public async Task TheServerStopsAnsweringEveryAdmittedReplicaExitsAtItsNextCheck()
    {
        // 10d (group 2): not a closed session but a silent server (docker pause) - the check's time-out is the
        // path; the server's sockets stay open.
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var a2 = scene.Start("A2", Generation.A);
        await a2.ReportsAsync(GateOpened);

        var paused = DateTimeOffset.Now;
        await database.PauseAsync();
        try
        {
            foreach (var replica in new[] { a1, a2 })
            {
                var lost = await replica.ReportsAsync(LeaseLost);
                Bounds.Within(paused, lost, Bounds.SilentServerNoticed);
                Assert.Contains("the check failed", lost.Text, StringComparison.Ordinal);
                Assert.Equal(ReplicaExit.LeaseLost, await replica.ExitsAsync());
                output.WriteLine($"{replica.Name}: noticed {(lost.At - paused).TotalMilliseconds:0} ms after the pause");
            }
        }
        finally
        {
            await database.UnpauseAsync();
        }
    }

    [Fact]
    public async Task AWaitingCandidatesSessionKilledItExitsAtItsNextRound()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(Waits);

        var killed = DateTimeOffset.Now;
        await database.TerminateSessionOfAsync("B1");
        var lost = await b1.ReportsAsync(LeaseLost);
        Bounds.Within(killed, lost, Bounds.Takeover);
        Assert.Equal(ReplicaExit.LeaseLost, await b1.ExitsAsync());
        Assert.Contains("the lease's connection failed", lost.Text, StringComparison.Ordinal);
        await a1.ReportsAfterAsync(HeartbeatHeld, lost.At);

        var holder = Assert.Single(await database.LeaseHoldersAsync());
        Assert.Equal(("A1", "ShareLock"), (holder.Key, holder.Value));
    }
}
