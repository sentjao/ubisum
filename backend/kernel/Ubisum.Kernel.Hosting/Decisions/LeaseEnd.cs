using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The process's exit code when a capability's lease task ends (Kernel spec 4.11, the lease, item 6; the author,
/// 19.12). A task that ends by an exception is never left to the runtime: an unawaited task's exception ends nothing,
/// and a forced crash skips every service's stop. Pure.
/// </summary>
internal static class LeaseEnd
{
    /// <summary>
    /// Null when the host's own stop ended it: the stop goes on with the code it has. Otherwise
    /// <see cref="ExitCodes.LeaseLost"/> for the lost lease, and <see cref="ExitCodes.Failed"/> for anything else — a
    /// failed post-lease step, a bug.
    /// </summary>
    /// <param name="ended">How the task ended.</param>
    /// <param name="stopping">The host's stop had begun.</param>
    public static int? ExitCodeOf(Exception ended, bool stopping) =>
        ended switch
        {
            OperationCanceledException or LeaseLostException when stopping => null,
            LeaseLostException => ExitCodes.LeaseLost,
            _ => ExitCodes.Failed,
        };
}
