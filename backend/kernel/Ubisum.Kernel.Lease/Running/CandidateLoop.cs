using System.Diagnostics;
using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The candidate loop (Kernel spec 4.11, the lease, item 3): every 200 ms with a small jitter, the reaper, the
/// exclusive try, else the shared try, else the next round — each lock a handle, every decision taken by
/// <see cref="RoundDecision"/> on what is read from <c>kernel_generations</c> under the lock just taken. Any failed
/// call ends the lease's session (<see cref="LeaseSession"/>) and goes on to the caller.
/// </summary>
/// <param name="session">The lease's session: the reaper (which logs what it ended), the tries.</param>
/// <param name="history">The generation history, read under each lock.</param>
/// <param name="ownStamp">The replica's own generation's stamp (KERNEL_GENERATION).</param>
/// <param name="log">The outcome at Information, waiting at Debug once per change.</param>
/// <param name="time">The pause between rounds (Kernel spec 3.1).</param>
/// <param name="jitter">The pause's jitter.</param>
public sealed class CandidateLoop(
    ILeaseSession session,
    IGenerationHistory history,
    GenerationStamp ownStamp,
    ILogger log,
    TimeProvider time,
    Random jitter)
{
    /// <summary>The pause between rounds, before its jitter.</summary>
    public static readonly TimeSpan Pause = TimeSpan.FromMilliseconds(200);

    /// <summary>
    /// The jitter's upper bound, included: a pause is 200 to 250 ms, so that two candidates do not stay in step.
    /// </summary>
    public const int JitterMillisecondsMax = 50;

    // What the replica last saw while waiting: the same every round is logged once.
    private string? _lastWaiting;

    /// <summary>Rounds until the replica leads, is admitted or is stale; the lock it keeps is in the outcome.</summary>
    public async Task<CandidateOutcome> RunAsync(CancellationToken cancellationToken)
    {
        while (true)
        {
            // The first action of every round (4.11, "The reaper", item 1):
            // so that the exclusive try finds the lock free.
            await session.TerminateSilentHoldersAsync(Reaper.Silence, cancellationToken);

            var outcome = await TryExclusiveAsync(cancellationToken) ??
                          await TrySharedAsync(cancellationToken);
            if (outcome is not null)
            {
                return outcome;
            }

            await PauseBeforeNextRoundAsync(cancellationToken);
        }
    }

    // Granted, the exclusive lock always ends the loop: kept by a leader, switched to shared, or released.
    private async Task<CandidateOutcome?> TryExclusiveAsync(CancellationToken cancellationToken)
    {
        await using var exclusive = await session.TryTakeAsync(LeaseMode.Exclusive, cancellationToken);
        if (exclusive is null)
        {
            return null;
        }

        var current = await history.ReadCurrentAsync(cancellationToken);
        var action = RoundDecision.UnderExclusive(current, ownStamp);
        switch (action)
        {
            case ExclusiveRoundAction.LeadTheFirstActivation:
            case ExclusiveRoundAction.LeadTheTakeover:
            case ExclusiveRoundAction.LeadAgain:
                log.LeadsInfo(action, Describe(current));
                return CandidateOutcome.Leader(exclusive.HandOver());

            case ExclusiveRoundAction.SwitchToSharedAndAdmit:
                var shared = await exclusive.SwitchToSharedAsync(cancellationToken);
                log.AdmittedByTheSwitchInfo(ownStamp);
                return CandidateOutcome.Admitted(shared);

            case ExclusiveRoundAction.ReleaseAndStale:
                log.StaleInfo(Describe(current));
                return CandidateOutcome.Stale;

            default:
                throw new UnreachableException();
        }
    }

    // Null: the next round.
    private async Task<CandidateOutcome?> TrySharedAsync(CancellationToken cancellationToken)
    {
        await using var shared = await session.TryTakeAsync(LeaseMode.Shared, cancellationToken);
        if (shared is null)
        {
            LogWaiting("both tries refused: a leader is activating");
            return null;
        }

        var current = await history.ReadCurrentAsync(cancellationToken);
        switch (RoundDecision.UnderShared(current, ownStamp))
        {
            case SharedRoundAction.KeepAndAdmit:
                log.AdmittedByTheSharedTryInfo(ownStamp);
                return CandidateOutcome.Admitted(shared.HandOver());

            case SharedRoundAction.ReleaseAndStale:
                log.StaleInfo(Describe(current));
                return CandidateOutcome.Stale;

            case SharedRoundAction.ReleaseAndWait:
                LogWaiting($"the shared lock granted, the current generation {Describe(current)}: released");
                return null;

            default:
                throw new UnreachableException();
        }
    }

    // 200 ms + a jitter of up to 50 ms, so that two candidates do not stay in step.
    private async Task PauseBeforeNextRoundAsync(CancellationToken cancellationToken)
    {
        var jitterMilliseconds = jitter.Next(0, JitterMillisecondsMax + 1);
        var jitterDelay = TimeSpan.FromMilliseconds(jitterMilliseconds);
        var pause = Pause + jitterDelay;
        await Task.Delay(pause, time, cancellationToken);
    }

    private void LogWaiting(string seen)
    {
        if (seen != _lastWaiting)
        {
            log.WaitsDebug(seen);
            _lastWaiting = seen;
        }
    }

    private static string Describe(CurrentGeneration? current) => current?.ToString() ?? "none";
}
