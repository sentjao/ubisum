using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The lease's session on PostgreSQL 18 (Kernel spec 4.11, the lease, items 2, 3 and 6): the two try-functions and
/// their conflicts between processes, the release, the look at <c>pg_locks</c>, the reaper's call, and the one door —
/// a failed call ends the session and frees every lock it held.
/// </summary>
public sealed class LeaseSessionTests(PostgreSqlServer server)
{
    private static CancellationToken Token => TestContext.Current.CancellationToken;

    [Fact]
    public async Task The_exclusive_lock_keeps_every_other_process_out()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "B1");

        await using var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);

        Assert.NotNull(exclusive);
        Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token));
        Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Shared, Token));
    }

    [Fact]
    public async Task Shared_locks_admit_each_other_and_keep_the_exclusive_try_out()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "A2");
        await using var c = await LeaseProcess.OpenAsync(capability, "B1");

        await using var first = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var second = await b.Lease.TryTakeAsync(LeaseMode.Shared, Token);

        Assert.NotNull(first);
        Assert.NotNull(second);
        Assert.Null(await c.Lease.TryTakeAsync(LeaseMode.Exclusive, Token));
    }

    [Fact]
    public async Task A_disposed_handle_frees_the_lock_for_another_process()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "B1");

        await using (await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token))
        {
            Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token));
        }

        await using var taken = await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        Assert.NotNull(taken);
        Assert.Empty(a.Log.Lines);
    }

    [Fact]
    public async Task The_winners_switch_leaves_only_the_shared_lock()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);

        await using var shared = await exclusive!.SwitchToSharedAsync(Token);

        Assert.Equal(
            new LeaseObservation(a.Lease.Backend, ["ShareLock"]),
            await a.Lease.ObserveAsync(TimeSpan.FromSeconds(2)),
            _same);
    }

    [Fact]
    public async Task The_look_at_pg_locks_shows_its_own_backend_and_each_mode_once()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        Assert.Equal(
            new LeaseObservation(a.Lease.Backend, []),
            await a.Lease.ObserveAsync(TimeSpan.FromSeconds(2)),
            _same);

        await using var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        await using var shared = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var again = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);

        Assert.Equal(
            new LeaseObservation(a.Lease.Backend, ["ExclusiveLock", "ShareLock"]),
            await a.Lease.ObserveAsync(TimeSpan.FromSeconds(2)),
            _same);
    }

    [Fact]
    public async Task A_failed_call_ends_the_session_and_the_server_frees_its_locks()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "B1");
        var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        await using (var admin = await capability.OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"SELECT pg_terminate_backend({a.Lease.Backend}, 5000)");
        }

        await Assert.ThrowsAnyAsync<NpgsqlException>(() => a.Lease.TryTakeAsync(LeaseMode.Shared, Token));

        Assert.False(a.Lease.IsOpen);
        await exclusive!.DisposeAsync();   // the session has ended: nothing to release, nothing logged
        Assert.Empty(a.Log.Lines);
        await using var taken = await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        Assert.NotNull(taken);
    }

    [Fact]
    public async Task Ended_it_is_closed_and_its_locks_are_free()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "B1");
        await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        var backend = a.Lease.Backend;

        await a.Lease.EndAsync();
        await a.Lease.EndAsync();

        Assert.False(a.Lease.IsOpen);
        await WaitUntilGoneAsync(capability, backend);
        await using var taken = await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        Assert.NotNull(taken);
    }

    // The client's close returns before the server's backend has gone and freed its locks (#102's flaky run): wait for
    // it, bounded at 5 s.
    private static async Task WaitUntilGoneAsync(TestCapability capability, int backend)
    {
        await using var admin = await capability.OpenAsAdminAsync();
        var query = $"SELECT pid::text FROM pg_catalog.pg_stat_activity WHERE pid = {backend}";
        for (var attempt = 0; attempt < 50 && (await Sql.ColumnAsync(admin, query)).Count > 0; attempt++)
        {
            await Task.Delay(100, Token);
        }

        Assert.Empty(await Sql.ColumnAsync(admin, query));
    }

    [Fact]
    public async Task The_reapers_call_ends_a_silent_holder_and_never_its_own_process()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var ghost = await LeaseProcess.OpenAsync(capability, "ghost");
        await ghost.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var me = await LeaseProcess.OpenAsync(capability, "me");
        await me.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await Task.Delay(TimeSpan.FromMilliseconds(1500), Token);

        var reaped = await me.Lease.TerminateSilentHoldersAsync(TimeSpan.FromSeconds(1), Token);

        Assert.Equal([new ReapedSession(ghost.Identity.Value, ghost.Lease.Backend, "terminated")], reaped);
        Assert.True(me.Lease.IsOpen);
        var line = Assert.Single(me.Log.Lines);
        Assert.Equal(
            (LogLevel.Warning,
             4140,
             $"The reaper ended {ghost.Identity.Value}'s backend {ghost.Lease.Backend}, " +
             "silent for longer than 00:00:01: terminated"),
            (line.Level, line.EventId, line.Text));
    }

    private static readonly IEqualityComparer<LeaseObservation> _same =
        EqualityComparer<LeaseObservation>.Create((x, y) => x!.Backend == y!.Backend && x.Modes.SequenceEqual(y.Modes));
}
