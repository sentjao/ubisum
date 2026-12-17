using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The lease's heartbeat (Kernel spec 4.11, the lease, items 2 and 6): while the replica holds the lease, every
/// <see cref="Interval"/> one look at <c>pg_locks</c> on the lease's own session — the lease's key, the expected mode,
/// the session's own backend (<see cref="LeaseCheck"/>). Whatever else it finds — the call failed or timed out, the lock
/// gone, another backend, an extra mode — the lease is lost: logged, the session ended (nothing released explicitly: the
/// server frees every lock with the session), then <see cref="LeaseLost"/> cancelled, and the checks stop.
/// <para>
/// The checks start when it is made and stop when it is disposed: <c>await using</c> around the work done under the
/// lease, the lock held in the expected mode all that time. While it runs it is the only user of the session (a
/// connection serves one call at a time); its disposal waits for a check in progress, so the session is free again once
/// <see cref="DisposeAsync"/> returns.
/// </para>
/// </summary>
public sealed class Heartbeat : IAsyncDisposable
{
    /// <summary>
    /// Every 2 s (the author, 28.11: "Let's say 2 sec"): with one check's time-out, the longest a lost lease goes
    /// unnoticed. A constant of the protocol on the lease's key — the reaper's silence is five of these
    /// (<see cref="Reaper.Silence"/>) — pinned by a unit test.
    /// </summary>
    public static readonly TimeSpan Interval = TimeSpan.FromSeconds(2);

    /// <summary>One check's command time-out: a server or a network that does not answer is a lost lease too.</summary>
    public static readonly TimeSpan CheckTimeout = TimeSpan.FromSeconds(2);

    private readonly ILeaseSession _session;
    private readonly LeaseMode _expected;
    private readonly ILogger _log;
    private readonly TimeProvider _time;
    private readonly CancellationTokenSource _stop = new();

    // Not disposed: its token outlives the heartbeat in the work that was done under the lease.
    private readonly CancellationTokenSource _lost = new();
    private readonly Task _checkUntilStopOrLostTask;

    /// <summary>Starts the checks of a lease that <paramref name="session"/> holds in the <paramref name="expected"/> mode.</summary>
    public Heartbeat(ILeaseSession session, LeaseMode expected, ILogger log, TimeProvider time)
    {
        _session = session;
        _expected = expected;
        _log = log;
        _time = time;
        _checkUntilStopOrLostTask = CheckUntilStoppedOrLostAsync();
    }

    /// <summary>Cancelled when a check finds the lease lost: the work done under the lease stops at once.</summary>
    public CancellationToken LeaseLost => _lost.Token;

    /// <summary>Stops the checks, after the one in progress, if any.</summary>
    public async ValueTask DisposeAsync()
    {
        await _stop.CancelAsync();
        await _checkUntilStopOrLostTask;
        _stop.Dispose();
    }

    private async Task CheckUntilStoppedOrLostAsync()
    {
        while (await WaitIntervalAsync())
        {
            if (!await IsHeldAsync())
            {
                await _session.EndAsync();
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
            await Task.Delay(Interval, _time, _stop.Token);
            return true;
        }
        catch (OperationCanceledException)
        {
            return false;
        }
    }

    private async Task<bool> IsHeldAsync()
    {
        LeaseObservation seen;
        try
        {
            seen = await _session.ObserveAsync(CheckTimeout);
        }
        catch (Exception failed)
        {
            // Whatever the cause, the lease can no longer be shown to be held: it is lost.
            _log.LeaseLostError("the check failed", failed);
            return false;
        }

        var problem = LeaseCheck.FindProblem(_expected, _session.Backend, seen);
        if (problem is not null)
        {
            _log.LeaseLostError(problem, failure: null);
            return false;
        }

        _log.HeartbeatHeldTrace(_expected, seen.Backend);
        return true;
    }
}
