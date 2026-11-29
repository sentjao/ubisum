using System.Diagnostics;
using Npgsql;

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
/// The candidate loop (Kernel spec 4.11, the lease, item 3) and the replica's action table: every 200 ms with a
/// small jitter, the reaper, the exclusive try, else the shared try, else the next round - every decision on what
/// is read from kernel_generations under the lock just taken.
/// </summary>
public static class CandidateLoop
{
    private enum Seen { None, Older, OwnActivating, OwnActive, Newer }

    public static async Task<Outcome> RunAsync(
        NpgsqlConnection lease,
        Replica me,
        ProcessIdentity identity,
        TimeSpan pauseBeforeSharedTry,
        Journal journal,
        CancellationToken cancellationToken)
    {
        var round = 0;
        string? lastReport = null;
        var barrierPassed = pauseBeforeSharedTry <= TimeSpan.Zero;

        while (true)
        {
            round++;
            string report;
            ReplicaEventKind reportKind;

            // 0. The reaper: every process holding the key and silent for longer than 10 s, ended with all its
            // sessions - so that the exclusive try below finds the lock free (4.11, "The reaper").
            await ReapSilentHoldersAsync(lease, identity, round, journal, cancellationToken);

            // 1. The exclusive try.
            if (await AdvisoryLock.TryExclusiveAsync(lease, cancellationToken))
            {
                var current = await GenerationHistory.ReadCurrentAsync(lease, cancellationToken);
                var head = $"round {round}: exclusive granted; current = {Describe(current)}";
                switch (See(me, current))
                {
                    case Seen.None:
                        journal.Report(ReplicaEventKind.LeadsTheFirstActivation, $"{head} -> LEADER (the first activation): records Activating and runs the post-lease steps");
                        return Outcome.Leader;

                    case Seen.Older:
                        journal.Report(ReplicaEventKind.LeadsTheTakeover, $"{head} -> LEADER: records Activating (the older one Superseded) and runs the post-lease steps");
                        return Outcome.Leader;

                    case Seen.OwnActivating:
                        journal.Report(ReplicaEventKind.LeadsAgain, $"{head} -> LEADER again: its leader is gone; runs every post-lease step again from the start");
                        return Outcome.Leader;

                    case Seen.OwnActive:
                        // A restarted replica that found no other holder. The winner's switch: the shared lock
                        // taken, then the exclusive one released - never a moment without a lock.
                        if (!await AdvisoryLock.TrySharedAsync(lease, cancellationToken))
                        {
                            throw new InvalidOperationException("the shared try failed while this session held the exclusive lock - a bug");
                        }

                        await AdvisoryLock.ReleaseExclusiveAsync(lease, cancellationToken);
                        journal.Report(ReplicaEventKind.AdmittedByTheExclusiveTry, $"{head} -> ADMITTED (its own, Active): switched to shared");
                        return Outcome.Admitted;

                    case Seen.Newer:
                        await AdvisoryLock.ReleaseExclusiveAsync(lease, cancellationToken);
                        journal.Report(ReplicaEventKind.Stale, $"{head} -> STALE: released; waits to be stopped");
                        return Outcome.Stale;

                    default:
                        throw new UnreachableException();
                }
            }

            // The spike's barrier: once, a pause just before the shared try (13.10: "a barrier just before an old
            // replica's shared try across a takeover").
            if (!barrierPassed)
            {
                barrierPassed = true;
                await PauseAtBarrierAsync(lease, round, pauseBeforeSharedTry, journal, cancellationToken);
            }

            // 2. The shared try.
            if (await AdvisoryLock.TrySharedAsync(lease, cancellationToken))
            {
                var current = await GenerationHistory.ReadCurrentAsync(lease, cancellationToken);
                var head = $"round {round}: exclusive refused; shared granted; current = {Describe(current)}";
                var seen = See(me, current);
                if (seen == Seen.OwnActive)
                {
                    journal.Report(ReplicaEventKind.AdmittedByTheSharedTry, $"{head} -> ADMITTED: keeps the shared lock");
                    return Outcome.Admitted;
                }

                await AdvisoryLock.ReleaseSharedAsync(lease, cancellationToken);
                if (seen == Seen.Newer)
                {
                    journal.Report(ReplicaEventKind.Stale, $"{head} -> STALE: released; waits to be stopped");
                    return Outcome.Stale;
                }

                reportKind = ReplicaEventKind.Waits;
                report = $"exclusive refused; shared granted; current = {Describe(current)} -> released, next round";
            }
            else
            {
                // 3. Neither: another replica holds the exclusive lock and activates.
                reportKind = ReplicaEventKind.KeptOutByALeader;
                report = "exclusive refused; shared refused (a leader is activating) -> next round";
            }

            // The same observation every 200 ms is printed once, with the round it began in.
            if (report != lastReport)
            {
                journal.Report(reportKind, $"round {round}: {report}");
                lastReport = report;
            }

            await Task.Delay(200 + Random.Shared.Next(0, 50), cancellationToken);
        }
    }

    // Every session it ended is reported - a line that never appears in a calm system (4.11, the reaper, item 7).
    private static async Task ReapSilentHoldersAsync(
        NpgsqlConnection lease, ProcessIdentity identity, int round, Journal journal, CancellationToken cancellationToken)
    {
        var started = Stopwatch.GetTimestamp();
        var reaped = await Reaper.TerminateSilentHoldersAsync(lease, identity, Reaper.Silence, cancellationToken);
        if (round == 1)
        {
            // Its cost, called every round (the author, 29.11: "Each round") - measured, not assumed.
            journal.Note($"round 1: the reaper's call took {Stopwatch.GetElapsedTime(started).TotalMilliseconds:0.0} ms");
        }

        foreach (var session in reaped)
        {
            journal.Report(
                ReplicaEventKind.TerminatedSilentHolder,
                $"round {round}: REAPER (WARNING): {session.ApplicationName}, PID {session.Pid}, silent for longer than " +
                $"{Reaper.Silence.TotalSeconds:0} s - {session.Outcome} ({Stopwatch.GetElapsedTime(started).TotalMilliseconds:0} ms)");
        }
    }

    // What the row says before the pause is read without a lock and only printed: a decision on it would go
    // stale while the replica waits - the reason every decision is made on what is read under a lock.
    private static async Task PauseAtBarrierAsync(
        NpgsqlConnection lease, int round, TimeSpan pause, Journal journal, CancellationToken cancellationToken)
    {
        var before = await GenerationHistory.ReadCurrentAsync(lease, cancellationToken);
        journal.Note($"round {round}: BARRIER (spike only) before the shared try, {pause.TotalSeconds:0} s; " +
            $"the row now, read without a lock and not used for any decision: current = {Describe(before)}");
        await Task.Delay(pause, cancellationToken);
        journal.Note($"round {round}: the barrier is over; the shared try follows");
    }

    private static Seen See(Replica me, CurrentGeneration? current) =>
        current switch
        {
            null => Seen.None,
            _ when current.Stamp == me.Stamp => current.State == "Active" ? Seen.OwnActive : Seen.OwnActivating,
            _ when string.CompareOrdinal(current.Stamp, me.Stamp) > 0 => Seen.Newer,
            _ => Seen.Older,
        };

    private static string Describe(CurrentGeneration? current) =>
        current is null ? "none" : $"{current.Stamp} {current.State}";
}
