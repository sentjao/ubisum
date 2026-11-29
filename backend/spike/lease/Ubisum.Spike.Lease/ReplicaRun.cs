using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>How a replica's run ended. The console turns it into the process's exit code.</summary>
public enum ReplicaExit
{
    /// <summary>Asked to stop: it released what it held (exit code 0).</summary>
    Stopped = 0,

    /// <summary>The registration refused its generation (exit code 1).</summary>
    StartRefused = 1,

    /// <summary>The lease lost: it stopped processing at once and released nothing (exit code 3).</summary>
    LeaseLost = 3,

    /// <summary>The spike's kill in a scenario test - the process's death: nothing released, its session ends.</summary>
    Killed = 9,
}

/// <summary>
/// What one replica runs with: its generation's identity, the database, the length of the simulated post-lease
/// steps, the spike's barrier before the first shared try, the named barriers of the activation, and the hook
/// before each heartbeat's check (a scenario holding it freezes the replica - 13.10, the reaper).
/// </summary>
public sealed record ReplicaOptions(
    Replica Me,
    string ConnectionString,
    TimeSpan PostLeaseSteps,
    TimeSpan PauseBeforeSharedTry,
    Func<ActivationBarrier, CancellationToken, Task> AtBarrier,
    Func<CancellationToken, Task>? BeforeEachHeartbeatCheck = null);

/// <summary>
/// One fake replica's whole life (Kernel spec 4.11, 13.10): the lease's connection, the registration at start,
/// the candidate loop with the action table, the leader's activation, the gate, the heartbeat while it holds a
/// lock, the stop. Run by the console (one process, one replica) and by the scenario tests (several in one
/// process, each with its own lease connection).
/// <para>
/// Two ways to end it: <c>stop</c> - an explicit release of what it holds (Ctrl+C); <c>kill</c> - nothing more is
/// done and the connection is closed, so to the server its session ends as at a process's death.
/// </para>
/// </summary>
public static class ReplicaRun
{
    /// <summary>
    /// The lease's connection's Npgsql <c>Timeout</c> (the connect time-out). A server that stops answering is given
    /// up by Npgsql 10.0.4 only after the command's time-out plus twice this value - measured 28.11 against a paused
    /// PostgreSQL 18: 2 s + 2 x 15 s = 32 s with the default, 2 s + 2 x 2 s = 6 s with 2 s, whatever the
    /// Cancellation Timeout; an own deadline instead does not help, as disposing a busy connection then blocks for
    /// 60 s. So it bounds how fast the heartbeat notices a silent server (spike value, flagged - not in the spec).
    /// </summary>
    public static readonly TimeSpan LeaseConnectTimeout = TimeSpan.FromSeconds(2);

    /// <summary>The capability's part of the process's identity - in the spike, the lease's own.</summary>
    public const string Capability = "lease";

    public static async Task<ReplicaExit> RunAsync(
        ReplicaOptions options, Action<ReplicaEvent> sink, CancellationToken stop, CancellationToken kill)
    {
        var journal = new Journal(options.Me.Name, sink);
        using var stopOrKill = CancellationTokenSource.CreateLinkedTokenSource(stop, kill);

        // A run is a process's life: a new identity at every start, never the previous run's (4.11, the reaper, item 4).
        var identity = ProcessIdentity.Start(Capability, options.Me.Name);
        var life = new Life(options, identity, journal, stopOrKill.Token, kill);

        // The lease's own connection: not pooled, direct, autocommit; every write of the generation's row goes
        // through it. Disposed at the end of the run whatever ended it - the session ends with it.
        // Opening it is not yet retried ("too many clients", 5.9 - a later item of spike 57): a failure here ends
        // the run with the exception.
        await using var lease = new NpgsqlConnection(LeaseConnectionString(options, identity));
        await lease.OpenAsync(kill);
        journal.Report(
            ReplicaEventKind.SessionOpened,
            $"the lease's connection is open, session PID {lease.ProcessID}, Application Name {identity}");
        try
        {
            return await life.RunAsync(lease);
        }
        catch (Exception) when (kill.IsCancellationRequested)
        {
            journal.Report(ReplicaEventKind.Killed, "KILLED (the spike's kill): nothing released; the session ends with the connection");
            return ReplicaExit.Killed;
        }
        catch (LeaseLostException lost)
        {
            journal.Report(ReplicaEventKind.LeaseLost, $"LEASE LOST: {lost.Message} -> stops processing at once and exits with 3 (the platform restarts it)");
            return ReplicaExit.LeaseLost;
        }
        catch (NpgsqlException failed)
        {
            // Outside a heartbeat - in the candidate loop, or writing the generation's row - a failed call on the
            // lease's connection is the same loss.
            journal.Report(ReplicaEventKind.LeaseLost, $"LEASE LOST: the lease's connection failed ({failed.GetType().Name}: {failed.Message}) -> exits with 3");
            return ReplicaExit.LeaseLost;
        }
    }

    // The process's identity as the session's Application Name: pg_stat_activity shows whose session it is, and
    // the reaper finds every session of a process by it.
    private static string LeaseConnectionString(ReplicaOptions options, ProcessIdentity identity) =>
        new NpgsqlConnectionStringBuilder(options.ConnectionString)
        {
            ApplicationName = identity.Value,
            Pooling = false,
            Timeout = (int)LeaseConnectTimeout.TotalSeconds,
        }.ConnectionString;

    // One run's steps, on the lease's connection; any cancellation by the kill goes up to RunAsync untouched.
    private sealed class Life(
        ReplicaOptions options, ProcessIdentity identity, Journal journal, CancellationToken stopOrKill, CancellationToken kill)
    {
        public async Task<ReplicaExit> RunAsync(NpgsqlConnection lease)
        {
            if (!await TryRegisterAsync(lease))
            {
                return ReplicaExit.StartRefused;
            }

            Outcome outcome;
            try
            {
                outcome = await CandidateLoop.RunAsync(
                    lease, options.Me, identity, options.PauseBeforeSharedTry, journal, stopOrKill);
            }
            catch (OperationCanceledException) when (!kill.IsCancellationRequested)
            {
                return Stopped("stopped in the loop; exit");
            }

            if (outcome == Outcome.Leader)
            {
                if (!await TryActivateAsync(lease))
                {
                    return ReplicaExit.Stopped;
                }

                outcome = Outcome.Admitted;
            }

            if (outcome == Outcome.Stale)
            {
                journal.Note("STALE: holds nothing, processes nothing. Ctrl+C to stop");
                await WaitUntilCancelledAsync(stopOrKill);
                kill.ThrowIfCancellationRequested();
                return Stopped("exit");
            }

            journal.Report(
                ReplicaEventKind.GateOpened,
                $"the gate OPENS: processing (holds the shared lock; the heartbeat every {Heartbeat.Interval.TotalSeconds:0} s). Ctrl+C to stop");
            await ProcessUntilStopAsync(lease);
            await AdvisoryLock.ReleaseSharedAsync(lease, CancellationToken.None);
            return Stopped("the gate closes; released the shared lock; exit");
        }

        private async Task<bool> TryRegisterAsync(NpgsqlConnection lease)
        {
            try
            {
                await GenerationHistory.RegisterAsync(lease, options.Me, kill);
            }
            catch (StartRefusedException refused)
            {
                journal.Report(ReplicaEventKind.StartRefused, $"START REFUSED: {refused.Message}");
                return false;
            }

            var me = options.Me;
            journal.Report(
                ReplicaEventKind.Registered,
                $"registered: stamp {me.Stamp}, revision {me.Revision}, version {me.AppVersion}; the candidate loop on key {AdvisoryLock.LeaseKey}");
            return true;
        }

        private async Task<bool> TryActivateAsync(NpgsqlConnection lease)
        {
            try
            {
                await Activation.RunAsync(
                    lease, options.Me, options.PostLeaseSteps, options.AtBarrier, options.BeforeEachHeartbeatCheck, journal, stopOrKill);
                return true;
            }
            catch (OperationCanceledException) when (!kill.IsCancellationRequested)
            {
                // Stopped before Active: the row stays Activating; the next replica to get the exclusive lock runs
                // the steps again from the start.
                await AdvisoryLock.ReleaseExclusiveAsync(lease, CancellationToken.None);
                Stopped("stopped during the activation: the row stays Activating; released the exclusive lock; exit");
                return false;
            }
        }

        // Admitted: "processing" until stopped, under the heartbeat; the lease lost ends it at once.
        private async Task ProcessUntilStopAsync(NpgsqlConnection lease)
        {
            await using var heartbeat = Heartbeat.Start(lease, LeaseMode.Shared, journal, options.BeforeEachHeartbeatCheck);
            using var processing = CancellationTokenSource.CreateLinkedTokenSource(stopOrKill, heartbeat.LeaseLost);
            await WaitUntilCancelledAsync(processing.Token);
            kill.ThrowIfCancellationRequested();
            heartbeat.ThrowIfLost();
        }

        private ReplicaExit Stopped(string text)
        {
            journal.Report(ReplicaEventKind.Stopped, text);
            return ReplicaExit.Stopped;
        }

        private static async Task WaitUntilCancelledAsync(CancellationToken cancellationToken)
        {
            try
            {
                await Task.Delay(Timeout.Infinite, cancellationToken);
            }
            catch (OperationCanceledException)
            {
                // Cancelled: the stop, the kill, or the lease lost - the caller says which.
            }
        }
    }
}
