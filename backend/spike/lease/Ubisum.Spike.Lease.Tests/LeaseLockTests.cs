using Moq;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// A lock on the lease's key as a handle (Kernel spec 4.11, the lease, item 3): released by its disposal only while the
/// session lives; a release that finds no lock is a bug reported, not thrown. The session is a Moq mock: each call on
/// it is recorded in order. xUnit makes a new instance of this class for every test (as MSTest does) - the constructor
/// is the set-up.
/// </summary>
public sealed class LeaseLockTests
{
    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly List<string> _calls = [];
    private readonly List<ReplicaEvent> _reports = [];
    private readonly Journal _journal;
    private bool _sessionOpen = true;
    private bool _releaseFindsTheLock = true;

    public LeaseLockTests()
    {
        _journal = new Journal("A1", _reports.Add, TimeProvider.System);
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
    public async Task DisposedOnALiveSessionItReleasesItsModeOnceHoweverOftenDisposed()
    {
        var shared = Lock(LeaseMode.Shared);

        await shared.DisposeAsync();
        await shared.DisposeAsync();

        Assert.Equal(["release Shared"], _calls);
        Assert.Empty(_reports);
    }

    [Fact]
    public async Task DisposedOnAnEndedSessionItReleasesNothing()
    {
        // The lease lost, a failed call or the kill: the server freed the lock with the session.
        var exclusive = Lock(LeaseMode.Exclusive);
        _sessionOpen = false;

        await exclusive.DisposeAsync();

        Assert.Empty(_calls);
    }

    [Fact]
    public async Task AReleaseThatFindsNoLockIsABugReportedNotThrown()
    {
        var shared = Lock(LeaseMode.Shared);
        _releaseFindsTheLock = false;

        await shared.DisposeAsync();

        var bug = Assert.Single(_reports);
        Assert.Equal(ReplicaEventKind.Bug, bug.Kind);
        Assert.Equal("BUG: released the Shared lock on key 42, but this session held none", bug.Text);
    }

    [Fact]
    public async Task AFailedReleaseIsSaidNotThrown()
    {
        var exclusive = Lock(LeaseMode.Exclusive);
        _session.Setup(session => session.ReleaseAsync(LeaseMode.Exclusive, It.IsAny<CancellationToken>()))
            .ThrowsAsync(new TimeoutException("the server did not answer"));

        await exclusive.DisposeAsync();

        var said = Assert.Single(_reports);
        Assert.Equal(ReplicaEventKind.Note, said.Kind);
        Assert.StartsWith("the release of the Exclusive lock failed (TimeoutException", said.Text, StringComparison.Ordinal);
    }

    [Fact]
    public async Task HandedOverTheOldHandleReleasesNothingAndTheNewOneReleases()
    {
        var taken = Lock(LeaseMode.Exclusive);

        var kept = taken.HandOver();
        await taken.DisposeAsync();
        Assert.Empty(_calls);

        await kept.DisposeAsync();
        Assert.Equal(["release Exclusive"], _calls);
    }

    [Fact]
    public async Task TheWinnersSwitchTakesTheSharedLockFirstThenReleasesTheExclusiveOne()
    {
        var exclusive = Lock(LeaseMode.Exclusive);

        var shared = await exclusive.SwitchToSharedAsync(CancellationToken.None);
        await exclusive.DisposeAsync();

        Assert.Equal(LeaseMode.Shared, shared.Mode);
        Assert.Equal(["try Shared", "release Exclusive"], _calls);
    }

    [Fact]
    public async Task TheSharedTryRefusedUnderItsOwnExclusiveLockIsABugThrown()
    {
        var exclusive = Lock(LeaseMode.Exclusive);
        _session.Setup(session => session.TryTakeAsync(LeaseMode.Shared, It.IsAny<CancellationToken>()))
            .ReturnsAsync((LeaseLock?)null);

        var bug = await Assert.ThrowsAsync<InvalidOperationException>(() => exclusive.SwitchToSharedAsync(CancellationToken.None));

        Assert.Equal("the shared try failed while this session held the exclusive lock - a bug", bug.Message);
        Assert.Empty(_calls);
    }

    [Fact]
    public async Task OnlyTheExclusiveLockSwitches() =>
        await Assert.ThrowsAsync<InvalidOperationException>(() => Lock(LeaseMode.Shared).SwitchToSharedAsync(CancellationToken.None));

    private LeaseLock Lock(LeaseMode mode) => new(_session.Object, mode, _journal);
}
