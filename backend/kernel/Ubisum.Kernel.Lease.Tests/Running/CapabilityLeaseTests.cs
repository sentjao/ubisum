using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// A capability's lease from the registered replica to its admission, on PostgreSQL 18 (Kernel spec 4.11, the lease,
/// items 3 and 6; the handover): spike 57's scenarios with real sessions, real locks and the real history.
/// </summary>
public sealed class CapabilityLeaseTests(PostgreSqlServer server)
{
    private static readonly TimeSpan _patience = TimeSpan.FromSeconds(10);

    private static CancellationToken Token => TestContext.Current.CancellationToken;

    [Fact]
    public async Task The_first_replica_activates_its_generation_and_is_admitted()
    {
        var capability = await server.CreateCapabilityAsync();
        var steps = new CountingSteps();
        await using var a = await TestReplica.StartAsync(capability, "A1", Stamps.Own, steps);

        var outcome = await a.Lease.RunUntilAdmittedAsync(Token);
        await using var lease = outcome.Lease;

        Assert.Equal(AdmissionOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(1, steps.Runs);
        Assert.Equal(
            new CurrentGeneration(Stamps.Own, GenerationState.Active),
            await a.History.ReadCurrentAsync(Token));
        Assert.Equal(["ShareLock"], (await a.Process.Lease.ObserveAsync(Heartbeat.CheckTimeout)).Modes);
        Assert.Equal(
            [4141, 4180, 4181],
            a.Process.Log.Lines.Where(line => line.Level == LogLevel.Information).Select(line => line.EventId));
    }

    [Fact]
    public async Task A_second_replica_of_the_generation_is_admitted_without_the_steps()
    {
        var capability = await server.CreateCapabilityAsync();
        var steps = new CountingSteps();
        await using var a = await TestReplica.StartAsync(capability, "A1", Stamps.Own, steps);
        await using var b = await TestReplica.StartAsync(capability, "A2", Stamps.Own, steps);

        var first = await a.Lease.RunUntilAdmittedAsync(Token);
        await using var aLease = first.Lease;
        var second = await b.Lease.RunUntilAdmittedAsync(Token);
        await using var bLease = second.Lease;

        Assert.Equal(AdmissionOutcomeKind.Admitted, second.Kind);
        Assert.Equal(1, steps.Runs);
    }

    [Fact]
    public async Task A_newer_generation_waits_for_the_old_ones_stop_then_supersedes_it()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var old = await TestReplica.StartAsync(capability, "A1", Stamps.Own, new CountingSteps());
        var oldLease = (await old.Lease.RunUntilAdmittedAsync(Token)).Lease!;
        var newSteps = new CountingSteps();
        await using var newer = await TestReplica.StartAsync(capability, "B1", Stamps.Newer, newSteps);

        var waiting = newer.Lease.RunUntilAdmittedAsync(Token);
        await Task.Delay(TimeSpan.FromMilliseconds(600), Token);
        Assert.False(waiting.IsCompleted);
        await oldLease.DisposeAsync();
        var outcome = await waiting.WaitAsync(_patience, Token);
        await using var newLease = outcome.Lease;

        Assert.Equal(AdmissionOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(1, newSteps.Runs);
        Assert.Equal(
            new CurrentGeneration(Stamps.Newer, GenerationState.Active),
            await newer.History.ReadCurrentAsync(Token));
    }

    [Fact]
    public async Task A_replica_of_an_older_generation_is_stale()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var older = await TestReplica.StartAsync(capability, "A1", Stamps.Own, new CountingSteps());
        await using var newer = await TestReplica.StartAsync(capability, "B1", Stamps.Newer, new CountingSteps());
        await using var newLease = (await newer.Lease.RunUntilAdmittedAsync(Token)).Lease;

        var outcome = await older.Lease.RunUntilAdmittedAsync(Token);

        Assert.Equal(AdmissionOutcome.Stale, outcome);
        Assert.Empty((await older.Process.Lease.ObserveAsync(Heartbeat.CheckTimeout)).Modes);
    }

    [Fact]
    public async Task The_lease_lost_during_the_steps_leaves_Activating_and_the_next_leader_runs_them_again()
    {
        var capability = await server.CreateCapabilityAsync();
        var endless = new EndlessSteps();
        await using var a = await TestReplica.StartAsync(capability, "A1", Stamps.Own, endless);
        var activating = a.Lease.RunUntilAdmittedAsync(Token);
        await endless.Began.WaitAsync(_patience, Token);

        await a.TerminateSessionAsync(capability);

        await Assert.ThrowsAsync<LeaseLostException>(() => activating.WaitAsync(_patience, Token));
        var steps = new CountingSteps();
        await using var b = await TestReplica.StartAsync(capability, "A2", Stamps.Own, steps);
        Assert.Equal(
            new CurrentGeneration(Stamps.Own, GenerationState.Activating),
            await b.History.ReadCurrentAsync(Token));
        var outcome = await b.Lease.RunUntilAdmittedAsync(Token);
        await using var bLease = outcome.Lease;
        Assert.Equal(AdmissionOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(1, steps.Runs);
        Assert.Contains(
            b.Process.Log.Lines,
            line => line.EventId == 4141 && line.Text.Contains(nameof(ExclusiveRoundAction.LeadAgain)));
    }

    [Fact]
    public async Task A_failed_call_while_waiting_is_the_lease_lost()
    {
        var capability = await server.CreateCapabilityAsync();
        var endless = new EndlessSteps();
        await using var leader = await TestReplica.StartAsync(capability, "A1", Stamps.Own, endless);
        using var stopLeader = CancellationTokenSource.CreateLinkedTokenSource(Token);
        var activating = leader.Lease.RunUntilAdmittedAsync(stopLeader.Token);
        await endless.Began.WaitAsync(_patience, Token);
        await using var waiter = await TestReplica.StartAsync(capability, "A2", Stamps.Own, new CountingSteps());
        var waiting = waiter.Lease.RunUntilAdmittedAsync(Token);
        await Task.Delay(TimeSpan.FromMilliseconds(400), Token);

        await waiter.TerminateSessionAsync(capability);

        await Assert.ThrowsAsync<LeaseLostException>(() => waiting.WaitAsync(_patience, Token));
        Assert.Contains(waiter.Process.Log.Lines, line => (line.Level, line.EventId) == (LogLevel.Error, 4121));
        await stopLeader.CancelAsync();
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => activating);
    }

    [Fact]
    public async Task The_lease_lost_once_admitted_is_seen_by_the_heartbeat()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await TestReplica.StartAsync(capability, "A1", Stamps.Own, new CountingSteps());
        await using var lease = (await a.Lease.RunUntilAdmittedAsync(Token)).Lease!;

        await a.TerminateSessionAsync(capability);

        await Task.Delay(Timeout.Infinite, lease.LeaseLost)
            .ContinueWith(_ => { }, TaskScheduler.Default)
            .WaitAsync(_patience, Token);
        Assert.True(lease.LeaseLost.IsCancellationRequested);
    }
}
