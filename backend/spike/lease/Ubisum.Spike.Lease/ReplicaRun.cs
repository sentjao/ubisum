using System.Security.Cryptography;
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
/// process, each with its own lease connection). The replica's composition root (1.7): the one place where its
/// instances are made - the session, the history, the loop, the activation, the clock, the start number.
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
    /// 60 s. So it bounds how fast the heartbeat notices a silent server (4.11, the lease, item 2).
    /// </summary>
    public static readonly TimeSpan LeaseConnectTimeout = TimeSpan.FromSeconds(2);

    /// <summary>The capability's part of the process's identity - in the spike, the lease's own.</summary>
    public const string Capability = "lease";

    public static async Task<ReplicaExit> RunAsync(
        ReplicaOptions options, Action<ReplicaEvent> sink, CancellationToken stop, CancellationToken kill)
    {
        var time = TimeProvider.System;
        var journal = new Journal(options.Me.Name, sink, time);
        using var stopOrKill = CancellationTokenSource.CreateLinkedTokenSource(stop, kill);

        // Before anything else, the platform's name of the revision against our Bicep's (4.11, "The generation", item 2).
        if (Registration.FindForeignRevision(options.Me) is { } foreign)
        {
            journal.Report(ReplicaEventKind.StartRefused, $"START REFUSED: {foreign}");
            return ReplicaExit.StartRefused;
        }

        // A run is a process's life: a new identity at every start, never the previous run's (4.11, the reaper, item 4).
        var identity = ProcessIdentity.Of(Capability, BitConverter.ToUInt32(RandomNumberGenerator.GetBytes(4)), options.Me.Name);

        // The lease's own connection: not pooled, direct, autocommit; every write of the generation's row goes
        // through it. Opening it is retried, never fatal (4.11, the lease, item 6; 5.9: "too many clients" in a
        // deployment's overlap); a failure no retry cures - a wrong password, a missing database - ends the run with
        // its exception. Disposed at the end of the run whatever ended it - the session ends with it.
        var opener = new LeaseConnectionOpener(new LeaseConnectionSource(LeaseConnectionString(options, identity)), journal, time);
        NpgsqlConnection opened;
        try
        {
            opened = await opener.OpenAsync(stopOrKill.Token);
        }
        catch (OperationCanceledException) when (kill.IsCancellationRequested)
        {
            journal.Report(ReplicaEventKind.Killed, "KILLED (the spike's kill) before the lease's connection opened");
            return ReplicaExit.Killed;
        }
        catch (OperationCanceledException)
        {
            journal.Report(ReplicaEventKind.Stopped, "stopped before the lease's connection opened; exit");
            return ReplicaExit.Stopped;
        }

        await using var connection = opened;
        journal.Report(
            ReplicaEventKind.SessionOpened,
            $"the lease's connection is open, session PID {connection.ProcessID}, Application Name {identity}");

        var session = new LeaseSession(connection, identity, journal, kill);
        var history = new GenerationHistory(session);
        var life = new Life(
            options,
            session,
            history,
            new CandidateLoop(session, history, journal, time, Random.Shared),
            new Activation(session, history, journal, time),
            journal,
            time,
            stopOrKill.Token,
            kill);
        try
        {
            return await life.RunAsync();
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
            // lease's connection is the same loss; the session ended with the call.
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

    // One run's steps on the lease's session; any cancellation by the kill goes up to RunAsync untouched. Every lock
    // is a handle held by `await using`: released at a stop, left to the session's end on a loss or the kill.
    private sealed class Life(
        ReplicaOptions options,
        ILeaseSession session,
        IGenerationHistory history,
        CandidateLoop loop,
        Activation activation,
        Journal journal,
        TimeProvider time,
        CancellationToken stopOrKill,
        CancellationToken kill)
    {
        public async Task<ReplicaExit> RunAsync()
        {
            if (!await TryRegisterAsync())
            {
                return ReplicaExit.StartRefused;
            }

            CandidateOutcome candidate;
            try
            {
                candidate = await loop.RunAsync(options.Me, options.PauseBeforeSharedTry, stopOrKill);
            }
            catch (OperationCanceledException) when (!kill.IsCancellationRequested)
            {
                return Stopped("stopped in the loop; exit");
            }

            if (candidate.Lock is null)
            {
                return await WaitAsStaleAsync();
            }

            // The lock the loop kept: the leader's exclusive one, switched to shared by the activation, or the shared one.
            await using var shared = candidate.Kind == Outcome.Leader ? await TryActivateAsync(candidate.Lock) : candidate.Lock;
            if (shared is null)
            {
                return ReplicaExit.Stopped;
            }

            journal.Report(
                ReplicaEventKind.GateOpened,
                $"the gate OPENS: processing (holds the shared lock; the heartbeat every {Heartbeat.Interval.TotalSeconds:0} s). Ctrl+C to stop");
            await ProcessUntilStopAsync();
            await shared.DisposeAsync();
            return Stopped("the gate closes; released the shared lock; exit");
        }

        private async Task<bool> TryRegisterAsync()
        {
            try
            {
                await history.RegisterAsync(options.Me, kill);
            }
            catch (StartRefusedException refused)
            {
                journal.Report(ReplicaEventKind.StartRefused, $"START REFUSED: {refused.Message}");
                return false;
            }

            var me = options.Me;
            journal.Report(
                ReplicaEventKind.Registered,
                $"registered: stamp {me.Stamp}, revision {me.Revision}, version {me.AppVersion}; the candidate loop on key {LeaseSession.LeaseKey}");
            return true;
        }

        // The shared lock's handle once Active; null when stopped during the activation.
        private async Task<LeaseLock?> TryActivateAsync(LeaseLock exclusiveLock)
        {
            await using var exclusive = exclusiveLock;
            try
            {
                return await activation.RunAsync(
                    exclusive, options.Me, options.PostLeaseSteps, options.AtBarrier, options.BeforeEachHeartbeatCheck, stopOrKill);
            }
            catch (OperationCanceledException) when (!kill.IsCancellationRequested)
            {
                // Stopped before Active: the row stays Activating; the next replica to get the exclusive lock runs
                // the steps again from the start.
                await exclusive.DisposeAsync();
                Stopped("stopped during the activation: the row stays Activating; released the exclusive lock; exit");
                return null;
            }
        }

        private async Task<ReplicaExit> WaitAsStaleAsync()
        {
            journal.Note("STALE: holds nothing, processes nothing. Ctrl+C to stop");
            await WaitUntilCancelledAsync(stopOrKill);
            kill.ThrowIfCancellationRequested();
            return Stopped("exit");
        }

        // Admitted: "processing" until stopped, under the heartbeat; the lease lost ends it at once. The heartbeat
        // is disposed before the shared lock's handle, declared by the caller first (3c-1).
        private async Task ProcessUntilStopAsync()
        {
            await using var heartbeat = new Heartbeat(session, LeaseMode.Shared, journal, time, options.BeforeEachHeartbeatCheck);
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
