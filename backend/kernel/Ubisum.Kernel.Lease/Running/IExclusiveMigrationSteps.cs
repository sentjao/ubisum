namespace Ubisum.Kernel.Lease;

/// <summary>
/// The leader's post-lease steps — the exclusive migration steps — under the exclusive lock (Kernel spec 4.11, the
/// handover, step 5): step 0, the pending builds, the final shape pass, the declared drops — what may run only once the
/// old writer has stopped. The Kernel's own work, on ordinary connections, never on the lease's. One implementation,
/// in <c>Ubisum.Kernel.Hosting</c> (row 1.12), with the steps' order in its <see cref="RunAsync"/>; the activation only
/// runs it under the heartbeat. A failure leaves the generation <c>Activating</c>, and the next leader runs every step
/// again from the start, so each step is safe to run again.
/// </summary>
public interface IExclusiveMigrationSteps
{
    /// <summary>Every step, in order; cancelled at once when the lease is lost or the process stops.</summary>
    Task RunAsync(CancellationToken cancellationToken);
}
