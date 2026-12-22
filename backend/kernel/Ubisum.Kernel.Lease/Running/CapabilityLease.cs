using System.Diagnostics;
using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// One capability's lease in one process (Kernel spec 4.11, the lease, items 1–3 and 6), from the registered replica
/// to its admission: the candidate loop; the leader's activation; the shared lock under the heartbeat. The gate opens
/// on what this returns (<see cref="CapabilityAdmission"/>).
/// </summary>
/// <param name="session">The lease's session; when it has ended, a failure is the lease lost.</param>
/// <param name="loop">The candidate loop.</param>
/// <param name="activation">The leader's activation.</param>
/// <param name="ownStamp">The replica's own generation's stamp.</param>
/// <param name="log">The lease lost by a failed call, at Error; the parts' own lines.</param>
/// <param name="time">The heartbeat's interval (Kernel spec 3.1).</param>
public sealed class CapabilityLease(
    ILeaseSession session,
    CandidateLoop loop,
    Activation activation,
    GenerationStamp ownStamp,
    ILogger log,
    TimeProvider time)
{
    /// <summary>
    /// Runs until the replica is admitted — the lease it keeps in the outcome — or stale. A stop cancels it: the row
    /// stays as it was (<c>Activating</c> during the activation), and every lock is released.
    /// </summary>
    /// <exception cref="LeaseLostException">A call on the lease's session failed, or the heartbeat found the lease lost
    /// during the post-lease steps.</exception>
    public async Task<AdmissionOutcome> RunUntilAdmittedAsync(CancellationToken cancellationToken)
    {
        try
        {
            return await AdmitAsync(cancellationToken);
        }
        catch (Exception failed) when (failed is not LeaseLostException && !session.IsOpen)
        {
            // The one door ended the session: any failed call on it is the lease lost (4.11, the lease, item 6).
            log.LeaseLostError("a call on the lease's session failed", failed);
            throw new LeaseLostException("a call on the lease's session failed", failed);
        }
    }

    private async Task<AdmissionOutcome> AdmitAsync(CancellationToken cancellationToken)
    {
        var candidate = await loop.RunAsync(cancellationToken);
        switch (candidate.Kind)
        {
            case CandidateOutcomeKind.Leader:
                await using (var exclusive = candidate.Lock!)
                {
                    var shared = await activation.RunAsync(exclusive, ownStamp, cancellationToken);
                    return Admit(shared);
                }

            case CandidateOutcomeKind.Admitted:
                return Admit(candidate.Lock!);

            case CandidateOutcomeKind.Stale:
                return AdmissionOutcome.Stale;

            default:
                throw new UnreachableException();
        }
    }

    private AdmissionOutcome Admit(LeaseLock shared) =>
        AdmissionOutcome.Admitted(new AdmittedLease(shared, session, log, time));
}
