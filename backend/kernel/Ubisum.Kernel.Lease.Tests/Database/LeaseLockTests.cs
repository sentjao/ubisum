using Microsoft.Extensions.Logging;
using Moq;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// A lock on the lease's key as a handle (Kernel spec 4.11, the lease, item 3): released by its disposal only while the
/// session lives; a release that finds no lock is a bug logged, not thrown. The session is a strict Moq mock; each call on
/// it is recorded in order.
/// </summary>
public sealed class LeaseLockTests
{
    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly List<string> _calls = [];
    private readonly ListLogger _log = new();
    private bool _sessionOpen = true;
    private bool _releaseFindsTheLock = true;

    public LeaseLockTests()
    {
        _session.SetupGet(session => session.IsOpen).Returns(() => _sessionOpen);
        _session.Setup(session => session.ReleaseAsync(It.IsAny<LeaseMode>(), It.IsAny<CancellationToken>()))
            .Returns<LeaseMode, CancellationToken>((mode, _) =>
            {
                _calls.Add($"release {mode}");
                return Task.FromResult(_releaseFindsTheLock);
            });
        _session.Setup(session => session.TryTakeAsync(It.IsAny<LeaseMode>(), It.IsAny<CancellationToken>()))
            .Returns<LeaseMode, CancellationToken>((mode, _) =>
            {
                _calls.Add($"try {mode}");
                return Task.FromResult<LeaseLock?>(Lock(mode));
            });
    }

    [Fact]
    public async Task Disposed_on_a_live_session_it_releases_its_mode_once_however_often_disposed()
    {
        var shared = Lock(LeaseMode.Shared);

        await shared.DisposeAsync();
        await shared.DisposeAsync();

        Assert.Equal(["release Shared"], _calls);
        Assert.Empty(_log.Lines);
    }

    [Fact]
    public async Task Disposed_on_an_ended_session_it_releases_nothing()
    {
        var exclusive = Lock(LeaseMode.Exclusive);
        _sessionOpen = false;

        await exclusive.DisposeAsync();

        Assert.Empty(_calls);
    }

    [Fact]
    public async Task A_release_that_finds_no_lock_is_a_bug_logged_not_thrown()
    {
        var shared = Lock(LeaseMode.Shared);
        _releaseFindsTheLock = false;

        await shared.DisposeAsync();

        Assert.Equal(
            [(LogLevel.Error, 4101, "BUG: released the Shared lock on the lease's key, but this session held none", (Exception?)null)],
            _log.Lines);
    }

    [Fact]
    public async Task A_failed_release_is_logged_not_thrown()
    {
        var exclusive = Lock(LeaseMode.Exclusive);
        _session.Setup(session => session.ReleaseAsync(LeaseMode.Exclusive, It.IsAny<CancellationToken>()))
            .ThrowsAsync(new TimeoutException("the server did not answer"));

        await exclusive.DisposeAsync();

        var line = Assert.Single(_log.Lines);
        Assert.Equal((LogLevel.Debug, 4102), (line.Level, line.EventId));
    }

    [Fact]
    public async Task Handed_over_the_old_handle_releases_nothing_and_the_new_one_releases()
    {
        var taken = Lock(LeaseMode.Exclusive);

        var kept = taken.HandOver();
        await taken.DisposeAsync();
        Assert.Empty(_calls);

        await kept.DisposeAsync();
        Assert.Equal(["release Exclusive"], _calls);
        Assert.Throws<InvalidOperationException>(taken.HandOver);
    }

    [Fact]
    public async Task The_winners_switch_takes_the_shared_lock_first_then_releases_the_exclusive_one()
    {
        var exclusive = Lock(LeaseMode.Exclusive);

        var shared = await exclusive.SwitchToSharedAsync(TestContext.Current.CancellationToken);
        await exclusive.DisposeAsync();

        Assert.Equal(LeaseMode.Shared, shared.Mode);
        Assert.Equal(["try Shared", "release Exclusive"], _calls);
    }

    [Fact]
    public async Task The_shared_try_refused_under_its_own_exclusive_lock_is_a_bug_thrown()
    {
        var exclusive = Lock(LeaseMode.Exclusive);
        _session.Setup(session => session.TryTakeAsync(LeaseMode.Shared, It.IsAny<CancellationToken>()))
            .ReturnsAsync((LeaseLock?)null);

        var bug = await Assert.ThrowsAsync<InvalidOperationException>(
            () => exclusive.SwitchToSharedAsync(TestContext.Current.CancellationToken));

        Assert.Equal("the shared try failed while this session held the exclusive lock - a bug", bug.Message);
        Assert.Empty(_calls);
    }

    [Fact]
    public async Task Only_the_exclusive_lock_switches() =>
        await Assert.ThrowsAsync<InvalidOperationException>(
            () => Lock(LeaseMode.Shared).SwitchToSharedAsync(TestContext.Current.CancellationToken));

    private LeaseLock Lock(LeaseMode mode) => new(_session.Object, mode, _log);
}
