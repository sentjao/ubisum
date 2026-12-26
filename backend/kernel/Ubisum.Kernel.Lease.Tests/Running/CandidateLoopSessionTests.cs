using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The candidate loop and the current generation's read on PostgreSQL 18 (Kernel spec 4.11, the lease, item 3): real
/// sessions, real locks, rows written by the test as the activation (row 1.7) will write them.
/// </summary>
public sealed class CandidateLoopSessionTests(PostgreSqlServer server)
{
    private static CancellationToken Token => TestContext.Current.CancellationToken;

    private static readonly TimeSpan _checkTimeout = TimeSpan.FromSeconds(2);

    [Fact]
    public async Task The_current_generation_is_the_newest_row_Activating_or_Active()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var history = new GenerationHistory(a.Lease);
        Assert.Null(await history.ReadCurrentAsync(Token));

        await InsertAsync(
            capability,
            (Stamps.OlderText, "Superseded"),
            (Stamps.OwnText, "Active"),
            (Stamps.NewerText, "Registered"));

        Assert.Equal(new CurrentGeneration(Stamps.Own, GenerationState.Active), await history.ReadCurrentAsync(Token));
    }

    [Fact]
    public async Task The_first_replica_leads_and_keeps_the_others_out()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "A2");

        var outcome = await LoopOf(a).RunAsync(Token);
        await using var exclusive = outcome.Lock;

        Assert.Equal(CandidateOutcomeKind.Leader, outcome.Kind);
        Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token));
        Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Shared, Token));
    }

    [Fact]
    public async Task A_second_replica_waits_for_the_leader_then_is_admitted_by_the_shared_try()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "A2");
        var leader = await LoopOf(a).RunAsync(Token);
        var waiting = LoopOf(b).RunAsync(Token);
        await Task.Delay(TimeSpan.FromMilliseconds(600), Token);
        Assert.False(waiting.IsCompleted);

        // What the activation will do (row 1.7): Active recorded under the exclusive lock, then the winner's switch.
        await InsertAsync(capability, (Stamps.OwnText, "Active"));
        await using var leadersShared = await leader.Lock!.SwitchToSharedAsync(Token);
        var admitted = await waiting.WaitAsync(TimeSpan.FromSeconds(5), Token);
        await using var bShared = admitted.Lock;

        Assert.Equal(CandidateOutcomeKind.Admitted, admitted.Kind);
        Assert.Contains(b.Log.Lines, line => (line.Level, line.EventId) == (LogLevel.Debug, 4145));
        Assert.Equal(["ShareLock"], (await b.Lease.ObserveAsync(_checkTimeout)).Modes);
    }

    [Fact]
    public async Task A_restarted_replica_of_the_Active_generation_is_admitted_by_the_winners_switch()
    {
        var capability = await server.CreateCapabilityAsync();
        await InsertAsync(capability, (Stamps.OwnText, "Active"));
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");

        var outcome = await LoopOf(a).RunAsync(Token);
        await using var shared = outcome.Lock;

        Assert.Equal(CandidateOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(["ShareLock"], (await a.Lease.ObserveAsync(_checkTimeout)).Modes);
    }

    [Fact]
    public async Task A_replica_of_an_older_generation_is_stale_and_holds_nothing()
    {
        var capability = await server.CreateCapabilityAsync();
        await InsertAsync(capability, (Stamps.NewerText, "Active"));
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");

        var outcome = await LoopOf(a).RunAsync(Token);

        Assert.Equal(CandidateOutcome.Stale, outcome);
        Assert.Empty((await a.Lease.ObserveAsync(_checkTimeout)).Modes);
    }

    private static CandidateLoop LoopOf(LeaseProcess process) =>
        new(
            process.Lease,
            new GenerationHistory(process.Lease),
            Stamps.Own,
            process.Log,
            TimeProvider.System,
            new Random());

    private static async Task InsertAsync(TestCapability capability, params (string Stamp, string State)[] rows)
    {
        await using var admin = await capability.OpenAsAdminAsync();
        foreach (var (stamp, state) in rows)
        {
            await Sql.ExecuteAsync(
                admin,
                $"""
                INSERT INTO kernel.kernel_generations (stamp, revision, app_version, state)
                VALUES ('{stamp}', 'rev-{stamp}', '1.0.0', '{state}')
                ON CONFLICT (stamp) DO UPDATE SET state = excluded.state
                """);
        }
    }
}
