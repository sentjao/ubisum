using Npgsql;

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
        await using var a = await Session.OpenAsync(capability, "A1");
        await using var b = await Session.OpenAsync(capability, "B1");

        await using var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);

        Assert.NotNull(exclusive);
        Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token));
        Assert.Null(await b.Lease.TryTakeAsync(LeaseMode.Shared, Token));
    }

    [Fact]
    public async Task Shared_locks_admit_each_other_and_keep_the_exclusive_try_out()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await Session.OpenAsync(capability, "A1");
        await using var b = await Session.OpenAsync(capability, "A2");
        await using var c = await Session.OpenAsync(capability, "B1");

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
        await using var a = await Session.OpenAsync(capability, "A1");
        await using var b = await Session.OpenAsync(capability, "B1");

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
        await using var a = await Session.OpenAsync(capability, "A1");
        var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);

        await using var shared = await exclusive!.SwitchToSharedAsync(Token);

        Assert.Equal(new LeaseObservation(a.Lease.Backend, ["ShareLock"]), await a.Lease.ObserveAsync(TimeSpan.FromSeconds(2)), Same);
    }

    [Fact]
    public async Task The_look_at_pg_locks_shows_its_own_backend_and_each_mode_once()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await Session.OpenAsync(capability, "A1");
        Assert.Equal(new LeaseObservation(a.Lease.Backend, []), await a.Lease.ObserveAsync(TimeSpan.FromSeconds(2)), Same);

        await using var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        await using var shared = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var again = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);

        Assert.Equal(
            new LeaseObservation(a.Lease.Backend, ["ExclusiveLock", "ShareLock"]),
            await a.Lease.ObserveAsync(TimeSpan.FromSeconds(2)),
            Same);
    }

    [Fact]
    public async Task A_failed_call_ends_the_session_and_the_server_frees_its_locks()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await Session.OpenAsync(capability, "A1");
        await using var b = await Session.OpenAsync(capability, "B1");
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
        await using var a = await Session.OpenAsync(capability, "A1");
        await using var b = await Session.OpenAsync(capability, "B1");
        await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);

        await a.Lease.EndAsync();
        await a.Lease.EndAsync();

        Assert.False(a.Lease.IsOpen);
        await using var taken = await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        Assert.NotNull(taken);
    }

    [Fact]
    public async Task The_reapers_call_ends_a_silent_holder_and_never_its_own_process()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var ghost = await Session.OpenAsync(capability, "ghost");
        await ghost.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var me = await Session.OpenAsync(capability, "me");
        await me.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await Task.Delay(TimeSpan.FromMilliseconds(1500), Token);

        var reaped = await me.Lease.TerminateSilentHoldersAsync(TimeSpan.FromSeconds(1), Token);

        Assert.Equal([new ReapedSession(ghost.Identity.Value, ghost.Lease.Backend, "terminated")], reaped);
        Assert.True(me.Lease.IsOpen);
    }

    private static readonly IEqualityComparer<LeaseObservation> Same =
        EqualityComparer<LeaseObservation>.Create((x, y) => x!.Backend == y!.Backend && x.Modes.SequenceEqual(y.Modes));

    /// <summary>A process's lease session: its connection, under the runtime role, with the process's identity.</summary>
    private sealed class Session(NpgsqlConnection connection, ProcessIdentity identity, ListLogger log) : IAsyncDisposable
    {
        public ProcessIdentity Identity => identity;

        public ListLogger Log => log;

        public LeaseSession Lease { get; } = new(connection, identity, log);

        public static async Task<Session> OpenAsync(TestCapability capability, string replica)
        {
            var identity = ProcessIdentity.Of("cap", (uint)Random.Shared.Next(), replica);
            return new Session(await capability.OpenAsProcessAsync(identity.Value), identity, new ListLogger());
        }

        public async ValueTask DisposeAsync()
        {
            await Lease.EndAsync();
            await connection.DisposeAsync();
        }
    }
}
