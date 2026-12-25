using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Moq;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The heartbeat (Kernel spec 4.11, the lease, items 2 and 6) against a strict mock of the session and a fake clock (3.1):
/// a check every interval; the lease lost — logged, the session ended, then <see cref="Heartbeat.LeaseLost"/> cancelled;
/// the disposal waits for a check in progress. Each call on the session is recorded in order.
/// </summary>
public sealed class HeartbeatTests
{
    private const int _backend = 1773;

    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly ListLogger _log = new();
    private readonly List<string> _calls = [];

    public HeartbeatTests()
    {
        _session.SetupGet(session => session.Backend).Returns(_backend);
        _session.Setup(session => session.EndAsync()).Callback(() => Record("end")).Returns(Task.CompletedTask);
    }

    [Fact]
    public void Its_interval_and_its_checks_time_out_are_constants_of_the_protocol()
    {
        // Frozen like the wire (4.11, the reaper, item 3): the reaper's silence is five heartbeats. Never change them.
        Assert.Equal(TimeSpan.FromSeconds(2), Heartbeat.Interval);
        Assert.Equal(TimeSpan.FromSeconds(2), Heartbeat.CheckTimeout);
        Assert.Equal(Reaper.Silence, 5 * Heartbeat.Interval);
    }

    [Fact]
    public async Task A_held_lock_is_checked_every_interval_and_logged_at_Trace()
    {
        Observes(new LeaseObservation(_backend, ["ShareLock"]));
        await using var heartbeat = new Heartbeat(_session.Object, LeaseMode.Shared, _log, _time);

        await _time.AdvanceUntilAsync(Heartbeat.Interval, () => _log.Lines.Count >= 2);

        Assert.All(_log.Lines, line => Assert.Equal(
            (LogLevel.Trace, 4120, "Heartbeat: the Shared lock on the lease's key held by backend 1773"),
            (line.Level, line.EventId, line.Text)));
        Assert.False(heartbeat.LeaseLost.IsCancellationRequested);
        Assert.DoesNotContain("end", Calls);
    }

    [Fact]
    public async Task No_lock_found_is_logged_then_the_session_ends_then_the_lease_is_lost()
    {
        Observes(new LeaseObservation(_backend, []));
        await using var heartbeat = new Heartbeat(_session.Object, LeaseMode.Shared, _log, _time);

        await LoseTheLeaseAsync(heartbeat);

        Assert.Equal(["observe", "end", "lost"], Calls);
        var line = Assert.Single(_log.Lines);
        Assert.Equal(
            (LogLevel.Error, 4121, "The lease is lost: no lock on the lease's key, though the session lives (expected ShareLock); the lease's session ends"),
            (line.Level, line.EventId, line.Text));
    }

    [Fact]
    public async Task A_failed_check_is_the_lease_lost_with_its_exception_in_the_log()
    {
        var failure = new TimeoutException("Timeout during reading attempt");
        _session.Setup(session => session.ObserveAsync(Heartbeat.CheckTimeout))
            .Callback(() => Record("observe"))
            .ThrowsAsync(failure);
        await using var heartbeat = new Heartbeat(_session.Object, LeaseMode.Exclusive, _log, _time);

        await LoseTheLeaseAsync(heartbeat);

        Assert.Equal(["observe", "end", "lost"], Calls);
        var line = Assert.Single(_log.Lines);
        Assert.Equal((LogLevel.Error, 4121, failure), (line.Level, line.EventId, line.Exception));
    }

    [Fact]
    public async Task Its_disposal_waits_for_the_check_in_progress_and_no_check_follows()
    {
        var answer = new TaskCompletionSource<LeaseObservation>(TaskCreationOptions.RunContinuationsAsynchronously);
        _session.Setup(session => session.ObserveAsync(Heartbeat.CheckTimeout))
            .Callback(() => Record("observe"))
            .Returns(answer.Task);
        var heartbeat = new Heartbeat(_session.Object, LeaseMode.Shared, _log, _time);
        await _time.AdvanceUntilAsync(Heartbeat.Interval, () => Calls.Contains("observe"));

        var disposal = heartbeat.DisposeAsync().AsTask();
        await Task.Delay(TimeSpan.FromMilliseconds(200), TestContext.Current.CancellationToken);
        Assert.False(disposal.IsCompleted);

        answer.SetResult(new LeaseObservation(_backend, ["ShareLock"]));
        await disposal.WaitAsync(TimeSpan.FromSeconds(5), TestContext.Current.CancellationToken);
        _time.Advance(10 * Heartbeat.Interval);

        Assert.Equal(["observe"], Calls);
        Assert.False(heartbeat.LeaseLost.IsCancellationRequested);
    }

    private string[] Calls
    {
        get
        {
            lock (_calls)
            {
                return [.. _calls];
            }
        }
    }

    private void Record(string call)
    {
        lock (_calls)
        {
            _calls.Add(call);
        }
    }

    private void Observes(LeaseObservation seen) =>
        _session.Setup(session => session.ObserveAsync(Heartbeat.CheckTimeout))
            .Callback(() => Record("observe"))
            .ReturnsAsync(seen);

    private async Task LoseTheLeaseAsync(Heartbeat heartbeat)
    {
        heartbeat.LeaseLost.Register(() => Record("lost"));
        await _time.AdvanceUntilAsync(Heartbeat.Interval, () => Calls.Contains("lost"));
    }
}
