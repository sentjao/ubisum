using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The one <see cref="IExclusiveMigrationSteps"/> (Kernel spec 4.11, the handover, step 5): the leader's post-lease
/// steps under the exclusive lock, in order. None yet: step 0 comes with plan row 1.12c; the pending builds, the final
/// shape pass and the declared drops with the storage map and the first read model (Later slices).
/// </summary>
internal sealed class ExclusiveMigrationSteps : IExclusiveMigrationSteps
{
    public Task RunAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}
