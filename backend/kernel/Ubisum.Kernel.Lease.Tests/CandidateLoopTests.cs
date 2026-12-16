using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Moq;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The candidate loop's orchestration (Kernel spec 4.11, the lease, item 3) against strict mocks of the session and the
/// generation history and a fake clock: the reaper first in every round, the exclusive try, else the shared try, each
/// lock kept, switched or released by the table. Each call on the mocks is recorded in order; the tries answer in turn.
/// </summary>
public sealed class CandidateLoopTests
{
    private static readonly CurrentGeneration OlderActive = new(Stamps.Older, GenerationState.Active);
    private static readonly CurrentGeneration OwnActivating = new(Stamps.Own, GenerationState.Activating);
    private static readonly CurrentGeneration OwnActive = new(Stamps.Own, GenerationState.Active);
    private static readonly CurrentGeneration NewerActive = new(Stamps.Newer, GenerationState.Active);

    private readonly Mock<ILeaseSession> _session = new(MockBehavior.Strict);
    private readonly Mock<IGenerationHistory> _history = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly ListLogger _log = new();
    private readonly List<string> _calls = [];
    private readonly Queue<bool> _grants = new();
    private readonly Queue<CurrentGeneration?> _reads = new();
    private IReadOnlyList<ReapedSession> _reaped = [];

    public CandidateLoopTests()
    {
        _session.SetupGet(session => session.IsOpen).Returns(true);
        _session.Setup(session => session.TerminateSilentHoldersAsync(Reaper.Silence, It.IsAny<CancellationToken>()))
            .Returns(() =>
            {
                Record("reap");
                return Task.FromResult(_reaped);
            });
        _session.Setup(session => session.TryTakeAsync(It.IsAny<LeaseMode>(), It.IsAny<CancellationToken>()))
            .Returns<LeaseMode, CancellationToken>((mode, _) =>
            {
                var granted = _grants.Dequeue();
                Record($"try {mode}: {(granted ? "granted" : "refused")}");
                return Task.FromResult(granted ? new LeaseLock(_session.Object, mode, _log) : null);
            });
        _session.Setup(session => session.ReleaseAsync(It.IsAny<LeaseMode>(), It.IsAny<CancellationToken>()))
            .Returns<LeaseMode, CancellationToken>((mode, _) =>
            {
                Record($"release {mode}");
                return Task.FromResult(true);
            });
        _history.Setup(history => history.ReadCurrentAsync(It.IsAny<CancellationToken>()))
            .Returns(() =>
            {
                var current = _reads.Dequeue();
                Record($"read {current?.ToString() ?? "none"}");
                return Task.FromResult(current);
            });
    }

    [Theory]
    [InlineData(null, "LeadTheFirstActivation")]
    [InlineData(Stamps.Older, "LeadTheTakeover")]
    [InlineData(Stamps.Own, "LeadAgain")]
    public async Task The_exclusive_lock_with_none_older_or_its_own_Activating_is_kept_by_the_leader(string? stamp, string action)
    {
        Grants(true);
        Reads(stamp is null ? null : stamp == Stamps.Own ? OwnActivating : OlderActive);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcomeKind.Leader, outcome.Kind);
        Assert.Equal(LeaseMode.Exclusive, outcome.Lock!.Mode);
        Assert.DoesNotContain(Calls, call => call.StartsWith("release"));
        var line = Assert.Single(_log.Lines);
        Assert.Equal((LogLevel.Information, 4141), (line.Level, line.EventId));
        Assert.Contains($"leader ({action})", line.Text);
    }

    [Fact]
    public async Task The_exclusive_lock_with_its_own_Active_switches_to_shared_never_without_a_lock()
    {
        Grants(true, true);
        Reads(OwnActive);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(LeaseMode.Shared, outcome.Lock!.Mode);
        Assert.Equal(["reap", "try Exclusive: granted", $"read {OwnActive}", "try Shared: granted", "release Exclusive"], Calls);
        Assert.Equal((LogLevel.Information, 4142), Event(Assert.Single(_log.Lines)));
    }

    [Fact]
    public async Task The_exclusive_lock_with_a_newer_current_is_released_and_the_replica_is_stale()
    {
        Grants(true);
        Reads(NewerActive);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcome.Stale, outcome);
        Assert.Equal(["reap", "try Exclusive: granted", $"read {NewerActive}", "release Exclusive"], Calls);
        Assert.Equal((LogLevel.Information, 4144), Event(Assert.Single(_log.Lines)));
    }

    [Fact]
    public async Task The_shared_lock_with_its_own_Active_is_kept_and_the_replica_admitted()
    {
        Grants(false, true);
        Reads(OwnActive);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(LeaseMode.Shared, outcome.Lock!.Mode);
        Assert.Equal(["reap", "try Exclusive: refused", "try Shared: granted", $"read {OwnActive}"], Calls);
        Assert.Equal((LogLevel.Information, 4143), Event(Assert.Single(_log.Lines)));
    }

    [Fact]
    public async Task The_shared_lock_with_a_newer_current_is_released_and_the_replica_is_stale()
    {
        Grants(false, true);
        Reads(NewerActive);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcome.Stale, outcome);
        Assert.Equal("release Shared", Calls[^1]);
    }

    [Fact]
    public async Task Both_tries_refused_is_the_next_round_after_the_pause_the_reaper_first_again()
    {
        Grants(false, false, true);
        Reads((CurrentGeneration?)null);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcomeKind.Leader, outcome.Kind);
        Assert.Equal(["reap", "try Exclusive: refused", "try Shared: refused", "reap", "try Exclusive: granted", "read none"], Calls);
        Assert.Equal(
            [(LogLevel.Debug, 4145), (LogLevel.Information, 4141)],
            _log.Lines.Select(Event));
    }

    [Fact]
    public async Task The_same_wait_seen_every_round_is_logged_once()
    {
        Grants(false, true, false, true, false, true, false, true);
        Reads(OlderActive, OlderActive, OlderActive, OwnActive);

        var outcome = await RunAsync();

        Assert.Equal(CandidateOutcomeKind.Admitted, outcome.Kind);
        Assert.Equal(3, Calls.Count(call => call == "release Shared"));
        Assert.Equal(
            [(LogLevel.Debug, 4145), (LogLevel.Information, 4143)],
            _log.Lines.Select(Event));
    }

    [Fact]
    public async Task Each_session_the_reaper_ended_is_a_Warning()
    {
        _reaped = [new ReapedSession("cap:0badf00d:B1", 4242, "terminated")];
        Grants(true);
        Reads((CurrentGeneration?)null);

        await RunAsync();

        Assert.Equal(
            (LogLevel.Warning, 4140, "The reaper ended cap:0badf00d:B1's backend 4242, silent for longer than 00:00:10: terminated"),
            (_log.Lines[0].Level, _log.Lines[0].EventId, _log.Lines[0].Text));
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

    private static (LogLevel, int) Event((LogLevel Level, int EventId, string Text, Exception? Exception) line) =>
        (line.Level, line.EventId);

    private void Record(string call)
    {
        lock (_calls)
        {
            _calls.Add(call);
        }
    }

    private void Grants(params bool[] answers)
    {
        foreach (var answer in answers)
        {
            _grants.Enqueue(answer);
        }
    }

    private void Reads(params CurrentGeneration?[] rows)
    {
        foreach (var row in rows)
        {
            _reads.Enqueue(row);
        }
    }

    private async Task<CandidateOutcome> RunAsync()
    {
        var loop = new CandidateLoop(_session.Object, _history.Object, Stamps.Own, _log, _time, new Random(57));
        var running = loop.RunAsync(TestContext.Current.CancellationToken);
        await _time.AdvanceUntilAsync(CandidateLoop.Pause, () => running.IsCompleted);
        return await running;
    }
}
