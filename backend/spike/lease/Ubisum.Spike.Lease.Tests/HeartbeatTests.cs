using Microsoft.Extensions.Time.Testing;
using Moq;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// The heartbeat (Kernel spec 4.11, the lease, items 2 and 6) against a mocked session and a fake clock
/// (<see cref="FakeTimeProvider"/>, 3.1): a check every interval; the lease lost - the session ended first, then the
/// processing cancelled.
/// </summary>
public sealed class HeartbeatTests
{
    private const int Backend = 1773;

    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly List<string> _calls = [];
    private readonly List<ReplicaEvent> _reports = [];
    private readonly TaskCompletionSource _held = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly Journal _journal;

    public HeartbeatTests()
    {
        _journal = new Journal("A1", Record, _time);
        _session.SetupGet(session => session.Backend).Returns(Backend);
        _session.Setup(session => session.EndAsync()).Callback(() => _calls.Add("end")).Returns(Task.CompletedTask);
    }

    [Fact]
    public async Task AHeldLockIsReportedAtEveryCheckAndTheLeaseStaysHeld()
    {
        Observes(new LeaseObservation(Backend, ["ShareLock"]));
        await using var heartbeat = new Heartbeat(_session.Object, LeaseMode.Shared, _journal, _time);

        _time.Advance(Heartbeat.Interval);
        await _held.Task.WaitAsync(TimeSpan.FromSeconds(5), TestContext.Current.CancellationToken);

        Assert.False(heartbeat.LeaseLost.IsCancellationRequested);
        Assert.Null(heartbeat.Problem);
        Assert.DoesNotContain("end", _calls);
    }

    [Fact]
    public async Task NoLockFoundEndsTheSessionThenTheLeaseIsLost()
    {
        Observes(new LeaseObservation(Backend, []));
        await using var heartbeat = new Heartbeat(_session.Object, LeaseMode.Shared, _journal, _time);

        await LoseTheLeaseAsync(heartbeat);

        Assert.Equal(["observe", "end", "lost"], _calls);
        var lost = Assert.Throws<LeaseLostException>(heartbeat.ThrowIfLost);
        Assert.Equal("no lock on key 42, though the session lives", lost.Message);
    }

    [Fact]
    public async Task AFailedCheckIsTheLeaseLost()
    {
        _session.Setup(session => session.ObserveAsync(Heartbeat.CheckTimeout))
            .Callback(() => _calls.Add("observe"))
            .ThrowsAsync(new TimeoutException("Timeout during reading attempt"));
        await using var heartbeat = new Heartbeat(_session.Object, LeaseMode.Exclusive, _journal, _time);

        await LoseTheLeaseAsync(heartbeat);

        Assert.Equal("the check failed (TimeoutException: Timeout during reading attempt)", heartbeat.Problem);
        Assert.Equal(["observe", "end", "lost"], _calls);
    }

    private void Observes(LeaseObservation seen) =>
        _session.Setup(session => session.ObserveAsync(Heartbeat.CheckTimeout))
            .Callback(() => _calls.Add("observe"))
            .ReturnsAsync(seen);

    private async Task LoseTheLeaseAsync(Heartbeat heartbeat)
    {
        var lost = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        heartbeat.LeaseLost.Register(() =>
        {
            _calls.Add("lost");
            lost.SetResult();
        });

        _time.Advance(Heartbeat.Interval);
        await lost.Task.WaitAsync(TimeSpan.FromSeconds(5), TestContext.Current.CancellationToken);
    }

    private void Record(ReplicaEvent report)
    {
        _reports.Add(report);
        if (report.Kind == ReplicaEventKind.HeartbeatHeld)
        {
            _held.TrySetResult();
        }
    }
}
