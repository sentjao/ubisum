using System.Diagnostics;

namespace Ubisum.Spike.Lease;

/// <summary>How the candidate loop ended for this replica.</summary>
public enum Outcome
{
    /// <summary>Holds the shared lock, its generation Active: its gate opens.</summary>
    Admitted,

    /// <summary>Holds the exclusive lock: records Activating and runs the post-lease steps (<see cref="Activation"/>).</summary>
    Leader,

    /// <summary>A newer generation is current: holds nothing, processes nothing, waits to be stopped.</summary>
    Stale,
}

/// <summary>
/// How the loop ended and the lock it kept - its handle, which the caller now owns and disposes: the exclusive one
/// for the leader, the shared one when admitted, none when stale (HLD 3.1 principle 12: a method that keeps a
/// resource says so in what it returns).
/// </summary>
public sealed record CandidateOutcome(Outcome Kind, LeaseLock? Lock)
{
    public static readonly CandidateOutcome Stale = new(Outcome.Stale, null);

    public static CandidateOutcome Leader(LeaseLock exclusive) => new(Outcome.Leader, exclusive);

    public static CandidateOutcome Admitted(LeaseLock shared) => new(Outcome.Admitted, shared);
}

/// <summary>
/// The candidate loop (Kernel spec 4.11, the lease, item 3): every 200 ms with a small jitter, the reaper, the
/// exclusive try, else the shared try, else the next round - each lock a handle, every decision taken by
/// <see cref="RoundDecision"/> on what is read from kernel_generations under the lock just taken.
/// </summary>
/// <param name="session">The lease's session: the reaper, the tries.</param>
/// <param name="history">The generation history, read under each lock.</param>
/// <param name="journal">Where each change of what the replica sees is reported - once, not every round.</param>
/// <param name="time">The pause between rounds and the reaper's measured call (Kernel spec 3.1).</param>
/// <param name="jitter">The pause's jitter.</param>
public sealed class CandidateLoop(
    ILeaseSession session, IGenerationHistory history, Journal journal, TimeProvider time, Random jitter)
{
    /// <summary>The pause between rounds, before its jitter.</summary>
    public static readonly TimeSpan Pause = TimeSpan.FromMilliseconds(200);

    /// <summary>The jitter's bound: a pause is 200 to 249 ms, so that two candidates do not stay in step.</summary>
    public const int JitterMilliseconds = 50;

    // The last waiting report: the same observation every round is reported once, with the round it began in.
    private string? _lastWaiting;

    public async Task<CandidateOutcome> RunAsync(Replica me, TimeSpan pauseBeforeSharedTry, CancellationToken cancellationToken)
    {
        _lastWaiting = null;
        var barrier = pauseBeforeSharedTry;
        for (var round = 1; ; round++)
        {
            // 0. The reaper: every process holding the key and silent for longer than 10 s, ended with all its
            // sessions - so that the exclusive try below finds the lock free (4.11, "The reaper").
            await ReapSilentHoldersAsync(round, cancellationToken);

            // 1. The exclusive try; 2. else the shared try - before it, once, the spike's barrier.
            var outcome = await TryExclusiveAsync(me, round, cancellationToken);
            if (outcome is null)
            {
                await PauseAtBarrierOnceAsync(round, barrier, cancellationToken);
                barrier = TimeSpan.Zero;
                outcome = await TrySharedAsync(me, round, cancellationToken);
            }

            if (outcome is not null)
            {
                return outcome;
            }

            await Task.Delay(Pause + TimeSpan.FromMilliseconds(jitter.Next(0, JitterMilliseconds)), time, cancellationToken);
        }
    }

    // Granted, the exclusive lock always ends the loop: kept by a leader, switched to shared, or released.
    private async Task<CandidateOutcome?> TryExclusiveAsync(Replica me, int round, CancellationToken cancellationToken)
    {
        await using var exclusive = await session.TryTakeAsync(LeaseMode.Exclusive, cancellationToken);
        if (exclusive is null)
        {
            return null;
        }

        var current = await history.ReadCurrentAsync(cancellationToken);
        var head = $"round {round}: exclusive granted; current = {Describe(current)}";
        switch (RoundDecision.Decide(LeaseMode.Exclusive, current, me.Stamp))
        {
            case RoundAction.LeadTheFirstActivation:
                journal.Report(ReplicaEventKind.LeadsTheFirstActivation, $"{head} -> LEADER (the first activation): records Activating and runs the post-lease steps");
                return CandidateOutcome.Leader(exclusive.HandOver());

            case RoundAction.LeadTheTakeover:
                journal.Report(ReplicaEventKind.LeadsTheTakeover, $"{head} -> LEADER: records Activating (the older one Superseded) and runs the post-lease steps");
                return CandidateOutcome.Leader(exclusive.HandOver());

            case RoundAction.LeadAgain:
                journal.Report(ReplicaEventKind.LeadsAgain, $"{head} -> LEADER again: its leader is gone; runs every post-lease step again from the start");
                return CandidateOutcome.Leader(exclusive.HandOver());

            case RoundAction.SwitchToSharedAndAdmit:
                var shared = await exclusive.SwitchToSharedAsync(cancellationToken);
                journal.Report(ReplicaEventKind.AdmittedByTheExclusiveTry, $"{head} -> ADMITTED (its own, Active): switched to shared");
                return CandidateOutcome.Admitted(shared);

            case RoundAction.ReleaseAndStale:
                await exclusive.DisposeAsync();
                journal.Report(ReplicaEventKind.Stale, $"{head} -> STALE: released; waits to be stopped");
                return CandidateOutcome.Stale;

            default:
                throw new UnreachableException();
        }
    }

    // Null: the next round.
    private async Task<CandidateOutcome?> TrySharedAsync(Replica me, int round, CancellationToken cancellationToken)
    {
        await using var shared = await session.TryTakeAsync(LeaseMode.Shared, cancellationToken);
        if (shared is null)
        {
            // 3. Neither: another replica holds the exclusive lock and activates.
            ReportWaiting(ReplicaEventKind.KeptOutByALeader, round, "exclusive refused; shared refused (a leader is activating) -> next round");
            return null;
        }

        var current = await history.ReadCurrentAsync(cancellationToken);
        var seen = $"exclusive refused; shared granted; current = {Describe(current)}";
        switch (RoundDecision.Decide(LeaseMode.Shared, current, me.Stamp))
        {
            case RoundAction.KeepSharedAndAdmit:
                journal.Report(ReplicaEventKind.AdmittedByTheSharedTry, $"round {round}: {seen} -> ADMITTED: keeps the shared lock");
                return CandidateOutcome.Admitted(shared.HandOver());

            case RoundAction.ReleaseAndStale:
                await shared.DisposeAsync();
                journal.Report(ReplicaEventKind.Stale, $"round {round}: {seen} -> STALE: released; waits to be stopped");
                return CandidateOutcome.Stale;

            case RoundAction.ReleaseAndWait:
                await shared.DisposeAsync();
                ReportWaiting(ReplicaEventKind.Waits, round, $"{seen} -> released, next round");
                return null;

            default:
                throw new UnreachableException();
        }
    }

    private void ReportWaiting(ReplicaEventKind kind, int round, string report)
    {
        if (report != _lastWaiting)
        {
            journal.Report(kind, $"round {round}: {report}");
            _lastWaiting = report;
        }
    }

    // Every session it ended is reported - a line that never appears in a calm system (4.11, the reaper, item 7).
    private async Task ReapSilentHoldersAsync(int round, CancellationToken cancellationToken)
    {
        var started = time.GetTimestamp();
        var reaped = await session.TerminateSilentHoldersAsync(Reaper.Silence, cancellationToken);
        if (round == 1)
        {
            // Its cost, called every round (the author, 29.11: "Each round") - measured, not assumed.
            journal.Note($"round 1: the reaper's call took {time.GetElapsedTime(started).TotalMilliseconds:0.0} ms");
        }

        foreach (var ended in reaped)
        {
            journal.Report(
                ReplicaEventKind.TerminatedSilentHolder,
                $"round {round}: REAPER (WARNING): {ended.ApplicationName}, PID {ended.Pid}, silent for longer than " +
                $"{Reaper.Silence.TotalSeconds:0} s - {ended.Outcome} ({time.GetElapsedTime(started).TotalMilliseconds:0} ms)");
        }
    }

    // The spike's barrier (13.10: "a barrier just before an old replica's shared try across a takeover"). What the
    // row says before the pause is read without a lock and only printed: a decision on it would go stale while the
    // replica waits - the reason every decision is made on what is read under a lock.
    private async Task PauseAtBarrierOnceAsync(int round, TimeSpan pause, CancellationToken cancellationToken)
    {
        if (pause <= TimeSpan.Zero)
        {
            return;
        }

        var before = await history.ReadCurrentAsync(cancellationToken);
        journal.Note($"round {round}: BARRIER (spike only) before the shared try, {pause.TotalSeconds:0} s; " +
            $"the row now, read without a lock and not used for any decision: current = {Describe(before)}");
        await Task.Delay(pause, time, cancellationToken);
        journal.Note($"round {round}: the barrier is over; the shared try follows");
    }

    private static string Describe(CurrentGeneration? current) =>
        current is null ? "none" : $"{current.Stamp} {current.State}";
}
