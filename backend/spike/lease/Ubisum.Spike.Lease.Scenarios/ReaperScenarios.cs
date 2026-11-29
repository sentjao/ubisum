using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The reaper and the heartbeat at 2 s (Kernel spec 4.11, "The reaper"; 13.10, spike 57; decided 28.-29.11). A
/// holder is frozen by holding its heartbeat before its next check (<see cref="FrozenHeartbeat"/>): its session
/// stays open and idle, as in a long GC pause or with its host gone without closing the connection.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class ReaperScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task AFrozenAdmittedHolderIsReapedTheNextGenerationLeadsAndTheHolderLosesItsLeaseOnWaking()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var freeze = new FrozenHeartbeat();
        var a1 = scene.Start("A1", Generation.A, freeze: freeze);
        await a1.ReportsAsync(GateOpened);
        freeze.Freeze();
        await freeze.ReachedAsync();
        var frozen = DateTimeOffset.Now;
        var b1 = scene.Start("B1", Generation.B);

        // A1's last sign of life is its last check, up to one interval before it froze.
        var reaped = await b1.ReportsAsync(TerminatedSilentHolder);
        AssertReapedOf("A1", reaped);
        Assert.InRange(reaped.At - frozen, Reaper.Silence - Heartbeat.Interval - TimeSpan.FromMilliseconds(500), Bounds.Reaped);
        var leads = await b1.ReportsAsync(LeadsTheTakeover);
        Bounds.Within(reaped.At, leads, Bounds.Takeover);
        await b1.ReportsAsync(GateOpened);

        var thawed = DateTimeOffset.Now;
        freeze.Thaw();
        var lost = await a1.ReportsAsync(LeaseLost);
        Bounds.Within(thawed, lost, TimeSpan.FromSeconds(2));
        Assert.Equal(ReplicaExit.LeaseLost, await a1.ExitsAsync());
        Assert.Equal("ShareLock", Assert.Single(await database.LeaseHoldersAsync()).Value);

        output.WriteLine($"reaped {(reaped.At - frozen).TotalSeconds:0.0} s after the freeze; the takeover {(leads.At - reaped.At).TotalMilliseconds:0} ms after the reap");
    }

    [Fact]
    public async Task AFrozenLeaderMidStepsIsReapedAndItsReplicaLeadsAgain()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var freeze = new FrozenHeartbeat();
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 60, freeze: freeze);
        await b1.ReportsAsync(RecordedActivating);
        var firstActivating = (await database.RowOfAsync(Generation.B)).FirstActivatingAt;
        var b2 = scene.Start("B2", Generation.B);
        await b2.ReportsAsync(KeptOutByALeader);
        freeze.Freeze();
        await freeze.ReachedAsync();

        AssertReapedOf("B1", await b2.ReportsAsync(TerminatedSilentHolder));
        await b2.ReportsAsync(LeadsAgain);
        await b2.ReportsAsync(RecordedActive);
        await b2.ReportsAsync(GateOpened);
        var row = await database.RowOfAsync(Generation.B);
        Assert.Equal(("Active", firstActivating), (row.State, row.FirstActivatingAt));

        freeze.Thaw();
        await b1.ReportsAsync(LeaseLost);
        Assert.Equal(ReplicaExit.LeaseLost, await b1.ExitsAsync());
        Assert.Equal("ShareLock", (await database.LeaseHoldersAsync())["B2"]);
    }

    [Fact]
    public async Task TwoCandidatesReapingOneFrozenHolderAtOnceOneLeadsTheOtherIsAdmittedAfterActive()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var freeze = new FrozenHeartbeat();
        var a1 = scene.Start("A1", Generation.A, freeze: freeze);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B, postLeaseStepsSeconds: 2);
        var b2 = scene.Start("B2", Generation.B, postLeaseStepsSeconds: 2);
        await b1.ReportsAsync(Waits);
        await b2.ReportsAsync(Waits);
        freeze.Freeze();
        await freeze.ReachedAsync();
        await b1.ReportsAsync(GateOpened);
        await b2.ReportsAsync(GateOpened);

        // One or both report the reap - two signals are one (4.11, the reaper, item 8); one leads.
        var reports = scene.Timeline.Reports;
        var reaps = reports.Where(report => report.Kind == TerminatedSilentHolder).ToList();
        Assert.NotEmpty(reaps);
        Assert.All(reaps, reap => AssertReapedOf("A1", reap, allowGone: true));
        var leader = Assert.Single(reports, report => report.Kind == LeadsTheTakeover).Replica;
        var active = Assert.Single(reports, report => report.Kind == RecordedActive && report.Replica != a1.Name);
        Assert.Equal(leader, active.Replica);
        var other = leader == b1.Name ? b2 : b1;
        Bounds.InOrder(active, await other.ReportsAsync(AdmittedByTheSharedTry));

        freeze.Thaw();
        Assert.Equal(ReplicaExit.LeaseLost, await a1.ExitsAsync());
        var holders = await database.LeaseHoldersAsync();
        Assert.Equal(("ShareLock", "ShareLock"), (holders["B1"], holders["B2"]));
    }

    [Fact]
    public async Task AHolderWhoseOnlySignOfLifeIsItsHeartbeatIsNeverReaped()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(GateOpened);
        var b1 = scene.Start("B1", Generation.B);
        await b1.ReportsAsync(Waits);

        // Longer than the threshold: A1's lease session is idle between its checks every 2 s, and that is enough.
        await scene.Timeline.AssertNothingDuringAsync(
            report => report.Kind == TerminatedSilentHolder, Reaper.Silence + TimeSpan.FromSeconds(3), "a living holder reaped");
        Assert.Equal("ShareLock", (await database.LeaseHoldersAsync())["A1"]);

        Assert.Equal(ReplicaExit.Stopped, await a1.StopAsync());
        await b1.ReportsAsync(LeadsTheTakeover);
        await b1.ReportsAsync(GateOpened);
    }

    // The reaper's report names the silent process by its identity, whose third part is the replica's name.
    private static void AssertReapedOf(string replica, ReplicaEvent reaped, bool allowGone = false)
    {
        Assert.Contains($":{replica}, PID ", reaped.Text, StringComparison.Ordinal);
        Assert.True(
            reaped.Text.EndsWith(")", StringComparison.Ordinal)
                && (reaped.Text.Contains("- terminated (", StringComparison.Ordinal)
                    || (allowGone && reaped.Text.Contains("- already gone (", StringComparison.Ordinal))),
            reaped.Text);
    }
}
