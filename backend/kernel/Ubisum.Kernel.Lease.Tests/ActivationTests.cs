using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Moq;
using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The leader's activation (Kernel spec 4.11, the lease, item 3; the handover, steps 4–6) against a mocked session,
/// history and steps, and a fake clock.
/// </summary>
public sealed class ActivationTests
{
    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly Mock<IGenerationWrites> _history = new(MockBehavior.Strict);
    private readonly Mock<IExclusiveMigrationSteps> _steps = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly ListLogger _log = new();
    private readonly List<string> _calls = [];

    public ActivationTests()
    {
        _session.Setup(session => session.IsOpen).Returns(true);
        _history.Setup(history => history.RecordActivatingAsync(Stamps.Own, It.IsAny<CancellationToken>()))
            .Callback(() => Record("Activating"))
            .Returns(Task.CompletedTask);
        _history.Setup(history => history.RecordActiveAsync(Stamps.Own, It.IsAny<CancellationToken>()))
            .Callback(() => Record("Active"))
            .Returns(Task.CompletedTask);
        _session.Setup(session => session.TryTakeAsync(LeaseMode.Shared, It.IsAny<CancellationToken>()))
            .Callback(() => Record("take Shared"))
            .ReturnsAsync(() => new LeaseLock(_session.Object, LeaseMode.Shared, _log));
        _session.Setup(session => session.ReleaseAsync(LeaseMode.Exclusive, It.IsAny<CancellationToken>()))
            .Callback(() => Record("release Exclusive"))
            .ReturnsAsync(true);
    }

    [Fact]
    public async Task Activating_the_steps_Active_then_the_winners_switch()
    {
        _steps.Setup(steps => steps.RunAsync(It.IsAny<CancellationToken>()))
            .Callback(() => Record("steps"))
            .Returns(Task.CompletedTask);

        var shared = await Activation().RunAsync(Exclusive(), Stamps.Own, TestContext.Current.CancellationToken);

        Assert.Equal(LeaseMode.Shared, shared.Mode);
        Assert.Equal(["Activating", "steps", "Active", "take Shared", "release Exclusive"], _calls);
        Assert.Equal(
            [(LogLevel.Information, 4180), (LogLevel.Information, 4181)],
            _log.Lines.Select(line => (line.Level, line.EventId)));
    }

    [Fact]
    public async Task A_failed_step_leaves_the_generation_Activating_and_the_exclusive_lock_held()
    {
        _steps.Setup(steps => steps.RunAsync(It.IsAny<CancellationToken>()))
            .ThrowsAsync(new InvalidOperationException("a step failed"));

        await Assert.ThrowsAsync<InvalidOperationException>(
            () => Activation().RunAsync(Exclusive(), Stamps.Own, TestContext.Current.CancellationToken));

        Assert.Equal(["Activating"], _calls);
    }

    [Fact]
    public async Task The_lease_lost_during_the_steps_stops_them_at_once()
    {
        _steps.Setup(steps => steps.RunAsync(It.IsAny<CancellationToken>()))
            .Returns<CancellationToken>(token => Task.Delay(Timeout.Infinite, token));
        _session.Setup(session => session.ObserveAsync(Heartbeat.CheckTimeout))
            .ThrowsAsync(new NpgsqlException("the connection is broken"));
        _session.Setup(session => session.EndAsync()).Returns(Task.CompletedTask);
        var activating = Activation().RunAsync(Exclusive(), Stamps.Own, TestContext.Current.CancellationToken);

        await _time.AdvanceUntilAsync(Heartbeat.Interval, () => activating.IsCompleted);

        var lost = await Assert.ThrowsAsync<LeaseLostException>(() => activating);
        Assert.IsAssignableFrom<OperationCanceledException>(lost.InnerException);
        Assert.Equal(["Activating"], _calls);
        _session.Verify(session => session.EndAsync(), Times.Once);
    }

    [Fact]
    public async Task A_stop_during_the_steps_is_not_the_lease_lost()
    {
        _steps.Setup(steps => steps.RunAsync(It.IsAny<CancellationToken>()))
            .Returns<CancellationToken>(token => Task.Delay(Timeout.Infinite, token));
        using var stop = new CancellationTokenSource();
        var activating = Activation().RunAsync(Exclusive(), Stamps.Own, stop.Token);

        await stop.CancelAsync();

        var stopped = await Assert.ThrowsAnyAsync<OperationCanceledException>(() => activating);
        Assert.IsNotType<LeaseLostException>(stopped);
        Assert.Equal(["Activating"], _calls);
    }

    private Activation Activation() => new(_session.Object, _history.Object, _steps.Object, _log, _time);

    private LeaseLock Exclusive() => new(_session.Object, LeaseMode.Exclusive, _log);

    private void Record(string call)
    {
        lock (_calls)
        {
            _calls.Add(call);
        }
    }
}
