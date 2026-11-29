using Microsoft.Extensions.Time.Testing;
using Moq;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// The candidate loop's orchestration (Kernel spec 4.11, the lease, item 3; the author, 28.11: "the internals of the
/// CandidateLoop should be tested, too") against a mocked session and generation history (Moq) and a fake clock: the
/// order of the calls - the reaper first in every round, the winner's switch's shared try before the exclusive
/// release - the lock kept or released, one report per change, the pause between rounds. What each round decides is
/// <see cref="RoundDecisionTests"/>.
/// </summary>
public sealed class CandidateLoopTests
{
    private static readonly Replica Me = new("B1", "20261127T1600000000000Z", "core--g2", "1.1");
    private static readonly CurrentGeneration OlderActive = new("20261127T1500000000000Z", "Active");
    private static readonly CurrentGeneration NewerActive = new("20261127T1700000000000Z", "Active");
    private static readonly CurrentGeneration OwnActive = new(Me.Stamp, "Active");

    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly Mock<IGenerationHistory> _history = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly List<string> _calls = [];
    private readonly List<ReplicaEvent> _reports = [];
    private readonly Queue<bool> _exclusiveTries = new();
    private readonly Queue<bool> _sharedTries = new();
    private readonly Queue<CurrentGeneration?> _reads = new();
    private readonly Queue<IReadOnlyList<ReapedSession>> _reaped = new();
    private readonly Journal _journal;

    public CandidateLoopTests()
    {
        _journal = new Journal(Me.Name, _reports.Add, _time);
        _session.SetupGet(session => session.IsOpen).Returns(true);
        _session.Setup(session => session.TerminateSilentHoldersAsync(Reaper.Silence, It.IsAny<CancellationToken>()))
            .Returns(() =>
            {
                _calls.Add("reaper");
                return Task.FromResult(_reaped.TryDequeue(out var reaped) ? reaped : []);
            });
        _session.Setup(session => session.TryTakeAsync(It.IsAny<LeaseMode>(), It.IsAny<CancellationToken>()))
            .Returns<LeaseMode, CancellationToken>((mode, _) =>
            {
                _calls.Add($"try {mode}");
                var granted = (mode == LeaseMode.Exclusive ? _exclusiveTries : _sharedTries).Dequeue();
                return Task.FromResult(granted ? new LeaseLock(_session.Object, mode, _journal) : null);
            });
        _session.Setup(session => session.ReleaseAsync(It.IsAny<LeaseMode>(), It.IsAny<CancellationToken>()))
            .Returns<LeaseMode, CancellationToken>((mode, _) =>
            {
                _calls.Add($"release {mode}");
                return Task.FromResult(true);
            });
        _history.Setup(history => history.ReadCurrentAsync(It.IsAny<CancellationToken>()))
            .Returns(() =>
            {
                _calls.Add("read");
                return Task.FromResult(_reads.Dequeue());
            });
    }

    [Fact]
    public async Task AnEmptyHistoryUnderTheExclusiveLockLeadsTheFirstActivationAndKeepsTheLock()
    {
        Rounds(exclusive: [true], reads: [null]);

        var outcome = await RunAsync();

        Assert.Equal(Outcome.Leader, outcome.Kind);
        Assert.Equal(LeaseMode.Exclusive, outcome.Lock?.Mode);
        Assert.Equal(["reaper", "try Exclusive", "read"], _calls);
        Assert.Equal([ReplicaEventKind.LeadsTheFirstActivation], Reports());
    }

    [Fact]
    public async Task TheWinnersSwitchTakesTheSharedLockBeforeTheExclusiveOneIsReleased()
    {
        Rounds(exclusive: [true], shared: [true], reads: [OwnActive]);

        var outcome = await RunAsync();

        Assert.Equal(Outcome.Admitted, outcome.Kind);
        Assert.Equal(LeaseMode.Shared, outcome.Lock?.Mode);
        Assert.Equal(["reaper", "try Exclusive", "read", "try Shared", "release Exclusive"], _calls);
        Assert.Equal([ReplicaEventKind.AdmittedByTheExclusiveTry], Reports());
    }

    [Fact]
    public async Task TheSharedTryRefusedUnderItsOwnExclusiveLockIsABugThrownAndTheExclusiveLockReleased()
    {
        Rounds(exclusive: [true], shared: [false], reads: [OwnActive]);

        var bug = await Assert.ThrowsAsync<InvalidOperationException>(RunAsync);

        Assert.Equal("the shared try failed while this session held the exclusive lock - a bug", bug.Message);
        Assert.Equal(["reaper", "try Exclusive", "read", "try Shared", "release Exclusive"], _calls);
    }

    [Fact]
    public async Task ANewerGenerationUnderTheExclusiveLockReleasesItOnceAndIsStale()
    {
        Rounds(exclusive: [true], reads: [NewerActive]);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcome.Stale, outcome);
        Assert.Equal(["reaper", "try Exclusive", "read", "release Exclusive"], _calls);
        Assert.Equal([ReplicaEventKind.Stale], Reports());
    }

    [Fact]
    public async Task ItsOwnActiveGenerationUnderTheSharedLockIsAdmittedAndKeepsIt()
    {
        Rounds(exclusive: [false], shared: [true], reads: [OwnActive]);

        var outcome = await RunAsync();

        Assert.Equal(Outcome.Admitted, outcome.Kind);
        Assert.Equal(LeaseMode.Shared, outcome.Lock?.Mode);
        Assert.Equal(["reaper", "try Exclusive", "try Shared", "read"], _calls);
        Assert.Equal([ReplicaEventKind.AdmittedByTheSharedTry], Reports());
    }

    [Fact]
    public async Task ANewerGenerationUnderTheSharedLockReleasesItOnceAndIsStale()
    {
        Rounds(exclusive: [false], shared: [true], reads: [NewerActive]);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcome.Stale, outcome);
        Assert.Equal(["reaper", "try Exclusive", "try Shared", "read", "release Shared"], _calls);
    }

    [Fact]
    public async Task TheSameObservationIsReportedOnceAndEveryRoundBeginsWithTheReaperAfterAPause()
    {
        // Rounds 1-3: a leader activates (both refused); 4-5: an older generation Active (shared granted, released);
        // 6: the older one gone - the takeover.
        Rounds(
            exclusive: [false, false, false, false, false, true],
            shared: [false, false, false, true, true],
            reads: [OlderActive, OlderActive, OlderActive]);
        var started = _time.GetTimestamp();

        var outcome = await RunAsync();

        Assert.Equal(Outcome.Leader, outcome.Kind);
        Assert.Equal(
            [ReplicaEventKind.KeptOutByALeader, ReplicaEventKind.Waits, ReplicaEventKind.LeadsTheTakeover],
            Reports());
        Assert.Equal(["round 1:", "round 4:", "round 6:"], _reports.Where(r => r.Kind != ReplicaEventKind.Note).Select(r => r.Text[..8]));
        Assert.Equal(6, _calls.Count(call => call == "reaper"));
        Assert.All(
            _calls.Select((call, at) => (call, at)).Where(c => c.call == "try Exclusive"),
            c => Assert.Equal("reaper", _calls[c.at - 1]));
        Assert.InRange(
            _time.GetElapsedTime(started),
            5 * CandidateLoop.Pause,
            5 * (CandidateLoop.Pause + TimeSpan.FromMilliseconds(CandidateLoop.JitterMilliseconds)));
    }

    [Fact]
    public async Task EverySessionTheReaperEndedIsReported()
    {
        _reaped.Enqueue([new ReapedSession("lease:0a1b2c3d:A1", 1801, "terminated"), new ReapedSession("lease:0a1b2c3d:A1", 1802, "terminated")]);
        Rounds(exclusive: [true], reads: [OlderActive]);

        await RunAsync();

        Assert.Equal(
            [ReplicaEventKind.TerminatedSilentHolder, ReplicaEventKind.TerminatedSilentHolder, ReplicaEventKind.LeadsTheTakeover],
            Reports());
        Assert.Contains("lease:0a1b2c3d:A1, PID 1802, silent for longer than 10 s - terminated", _reports[^2].Text, StringComparison.Ordinal);
    }

    private void Rounds(bool[] exclusive, CurrentGeneration?[] reads, bool[]? shared = null)
    {
        foreach (var granted in exclusive)
        {
            _exclusiveTries.Enqueue(granted);
        }

        foreach (var granted in shared ?? [])
        {
            _sharedTries.Enqueue(granted);
        }

        foreach (var read in reads)
        {
            _reads.Enqueue(read);
        }
    }

    // The mocks answer at once, so the loop runs until its next pause; the fake clock is moved on 1 ms at a time
    // until the loop ends - a pause of 200-249 ms passes exactly.
    private async Task<CandidateOutcome> RunAsync()
    {
        var loop = new CandidateLoop(_session.Object, _history.Object, _journal, _time, new Random(57));
        var run = loop.RunAsync(Me, pauseBeforeSharedTry: TimeSpan.Zero, CancellationToken.None);
        while (!run.IsCompleted)
        {
            _time.Advance(TimeSpan.FromMilliseconds(1));
            await Task.Yield();
        }

        return await run;
    }

    // The reports a test asserts: the facts, without the lines for the reader.
    private ReplicaEventKind[] Reports() =>
        [.. _reports.Where(report => report.Kind != ReplicaEventKind.Note).Select(report => report.Kind)];
}
