using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>The lease is lost: the processing stops at once and the process exits (Kernel spec 4.11, the lease, item 6).</summary>
public sealed class LeaseLostException(string message) : Exception(message);

/// <summary>
/// The lease's heartbeat (Kernel spec 4.11, the lease, items 2 and 6): while the replica holds the lease, every
/// <see cref="Interval"/> one look at pg_locks on the lease's own connection - the lease's key, the expected mode,
/// the lease's own backend. Whatever else it finds - the call failed or timed out, the lock gone, another backend,
/// an extra mode - the lease is lost: <see cref="LeaseLost"/> is cancelled and the processing stops at once.
/// While it runs it is the only user of the lease's connection; disposing it waits for a check in progress, so the
/// connection is free again once DisposeAsync returns.
/// </summary>
public sealed class Heartbeat : IAsyncDisposable
{
    /// <summary>"Every few seconds" (4.11): with one check's time-out, the longest a lost lease goes unnoticed.</summary>
    public static readonly TimeSpan Interval = TimeSpan.FromSeconds(5);

    /// <summary>One check's limit: a server or a network that does not answer is a lost lease too.</summary>
    public static readonly TimeSpan CheckTimeout = TimeSpan.FromSeconds(2);

    private readonly NpgsqlConnection _lease;
    private readonly LeaseMode _expected;
    private readonly int _leaseBackend;
    private readonly Journal _journal;
    private readonly CancellationTokenSource _stop = new();
    private readonly CancellationTokenSource _lost = new();
    private readonly Task _checks;

    private Heartbeat(NpgsqlConnection lease, LeaseMode expected, Journal journal)
    {
        _lease = lease;
        _expected = expected;
        _leaseBackend = lease.ProcessID;
        _journal = journal;
        _checks = CheckUntilStoppedOrLostAsync();
    }

    /// <summary>Starts the checks; the caller holds the lease in the expected mode until it disposes the heartbeat.</summary>
    public static Heartbeat Start(NpgsqlConnection lease, LeaseMode expected, Journal journal) =>
        new(lease, expected, journal);

    /// <summary>Cancelled when a check finds the lease lost.</summary>
    public CancellationToken LeaseLost => _lost.Token;

    /// <summary>What the failed check found; null while the lease is held.</summary>
    public string? Problem { get; private set; }

    /// <summary>After a cancellation: if it was the lease lost, says so by a <see cref="LeaseLostException"/>.</summary>
    public void ThrowIfLost()
    {
        if (_lost.IsCancellationRequested)
        {
            throw new LeaseLostException(Problem!);
        }
    }

    public async ValueTask DisposeAsync()
    {
        await _stop.CancelAsync();
        await _checks;
        _stop.Dispose();
        _lost.Dispose();
    }

    private async Task CheckUntilStoppedOrLostAsync()
    {
        while (await WaitIntervalAsync())
        {
            var problem = await CheckOnceAsync();
            if (problem is not null)
            {
                Problem = problem;
                _journal.Note($"HEARTBEAT: {problem} -> the lease is lost");
                await _lost.CancelAsync();
                return;
            }
        }
    }

    // False once the heartbeat is disposed.
    private async Task<bool> WaitIntervalAsync()
    {
        try
        {
            await Task.Delay(Interval, _stop.Token);
            return true;
        }
        catch (OperationCanceledException)
        {
            return false;
        }
    }

    // Null when the lease is held as expected; otherwise the problem.
    private async Task<string?> CheckOnceAsync()
    {
        LeaseObservation seen;
        try
        {
            seen = await AdvisoryLock.ObserveAsync(_lease, CheckTimeout);
        }
        catch (Exception failed)
        {
            // Whatever the cause, the lease can no longer be shown to be held: the answer is "lost" - in the log
            // and by the exit, never swallowed.
            return $"the check failed ({failed.GetType().Name}: {failed.Message})";
        }

        var problem = LeaseCheck.FindProblem(_expected, _leaseBackend, seen);
        if (problem is null)
        {
            _journal.Report(
                ReplicaEventKind.HeartbeatHeld,
                $"heartbeat: {LeaseCheck.PgLocksMode(_expected)} on key {AdvisoryLock.LeaseKey} held by backend {seen.Backend}");
        }

        return problem;
    }
}
