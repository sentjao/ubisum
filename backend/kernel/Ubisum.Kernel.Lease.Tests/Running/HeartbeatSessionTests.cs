using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The heartbeat on a real lease session, PostgreSQL 18 (Kernel spec 4.11, the lease, items 2 and 6): a held lock stays
/// held; a session ended by the server, or a lock in a mode not expected, is the lease lost — and the lost session's
/// locks are free for another process. The interval runs on a fake clock; the checks are real.
/// </summary>
public sealed class HeartbeatSessionTests(PostgreSqlServer server)
{
    private static CancellationToken Token => TestContext.Current.CancellationToken;

    private readonly FakeTimeProvider _time = new();

    [Fact]
    public async Task A_held_shared_lock_stays_held_check_after_check()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var shared = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);

        await using (var heartbeat = new Heartbeat(a.Lease, LeaseMode.Shared, a.Log, _time))
        {
            await _time.AdvanceUntilAsync(Heartbeat.Interval, () => a.Log.Lines.Count >= 3);
            Assert.False(heartbeat.LeaseLost.IsCancellationRequested);
        }

        Assert.All(a.Log.Lines, line => Assert.Equal((LogLevel.Trace, 4120), (line.Level, line.EventId)));
        Assert.True(a.Lease.IsOpen);
    }

    [Fact]
    public async Task A_session_ended_by_the_server_is_the_lease_lost_at_the_next_check()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var shared = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var heartbeat = new Heartbeat(a.Lease, LeaseMode.Shared, a.Log, _time);
        await using (var admin = await capability.OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"SELECT pg_terminate_backend({a.Lease.Backend}, 5000)");
        }

        await _time.AdvanceUntilAsync(Heartbeat.Interval, () => heartbeat.LeaseLost.IsCancellationRequested);

        var line = Assert.Single(a.Log.Lines);
        Assert.Equal((LogLevel.Error, 4121), (line.Level, line.EventId));
        Assert.NotNull(line.Exception);
        Assert.False(a.Lease.IsOpen);
    }

    [Fact]
    public async Task The_exclusive_lock_left_beside_the_shared_one_is_the_lease_lost_and_both_are_freed()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var a = await LeaseProcess.OpenAsync(capability, "A1");
        await using var b = await LeaseProcess.OpenAsync(capability, "B1");
        await using var exclusive = await a.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        await using var shared = await a.Lease.TryTakeAsync(LeaseMode.Shared, Token);
        await using var heartbeat = new Heartbeat(a.Lease, LeaseMode.Shared, a.Log, _time);

        await _time.AdvanceUntilAsync(Heartbeat.Interval, () => heartbeat.LeaseLost.IsCancellationRequested);

        var line = Assert.Single(a.Log.Lines);
        Assert.Equal(
            (LogLevel.Error, 4121, "The lease is lost: holds ExclusiveLock + ShareLock on the lease's key, expected only ShareLock; the lease's session ends"),
            (line.Level, line.EventId, line.Text));
        await using var taken = await b.Lease.TryTakeAsync(LeaseMode.Exclusive, Token);
        Assert.NotNull(taken);
    }
}
