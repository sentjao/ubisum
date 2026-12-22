using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The lease of an admitted replica (Kernel spec 4.11, the lease, items 2 and 6): its shared lock, checked by the
/// heartbeat every 2 s for as long as it is held. The gate opens on it (<see cref="CapabilityAdmission.Open"/>);
/// <see cref="LeaseLost"/> closes the gate and ends the process. Disposed at the stop, after every service's own (10.4;
/// the author, 22.12: no proven drain): the heartbeat stopped first, then the shared lock released.
/// </summary>
public sealed class AdmittedLease : IAsyncDisposable
{
    private readonly LeaseLock _shared;
    private readonly Heartbeat _heartbeat;

    /// <summary>Starts the heartbeat over <paramref name="shared"/>, which this lease now owns.</summary>
    public AdmittedLease(LeaseLock shared, ILeaseSession session, ILogger log, TimeProvider time)
    {
        if (shared.Mode != LeaseMode.Shared)
        {
            throw new InvalidOperationException("an admitted replica holds the shared lock - a bug");
        }

        _shared = shared;
        _heartbeat = new Heartbeat(session, LeaseMode.Shared, log, time);
    }

    /// <summary>
    /// Cancelled when the heartbeat finds the lease lost: the session has ended, and the server has freed its lock.
    /// The process's gate is closed from that moment, and the process exits (4.11, the lease, item 6).
    /// </summary>
    public CancellationToken LeaseLost => _heartbeat.LeaseLost;

    /// <summary>The stop: the heartbeat first, then the shared lock — released if the session still lives.</summary>
    public async ValueTask DisposeAsync()
    {
        await _heartbeat.DisposeAsync();
        await _shared.DisposeAsync();
    }
}
