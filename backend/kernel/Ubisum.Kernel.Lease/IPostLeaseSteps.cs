namespace Ubisum.Kernel.Lease;

/// <summary>
/// The leader's post-lease steps under the exclusive lock (Kernel spec 4.11, the handover, step 5): step 0, the
/// pending builds, the final shape pass, the declared drops — the Kernel's own work, on ordinary connections, never on
/// the lease's. Supplied by the rows that bring storage and migrations; the activation only runs them under the
/// heartbeat. A failure leaves the generation <c>Activating</c>, and the next leader runs every step again from the
/// start, so each step is safe to run again.
/// </summary>
public interface IPostLeaseSteps
{
    /// <summary>Every step, in order; cancelled at once when the lease is lost or the process stops.</summary>
    Task RunAsync(CancellationToken cancellationToken);
}
