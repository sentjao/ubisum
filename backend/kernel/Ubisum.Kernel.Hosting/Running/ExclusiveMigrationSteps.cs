using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability's post-lease steps under the exclusive lock (Kernel spec 4.11, the handover, step 5), in order. Step 0
/// (<see cref="StepZero"/>, plan row 1.12c); the pending builds, the final shape pass and the declared drops come with
/// the storage map and the first read model (Later slices).
/// </summary>
/// <param name="capability">The capability's databases and store, as its section gave them at registration.</param>
/// <param name="process">The process: its generation and identity.</param>
/// <param name="credentials">The DDL identity's Entra credential.</param>
/// <param name="log">The host's lines, each naming its capability.</param>
/// <param name="time">The steps' pauses (Kernel spec 3.1).</param>
/// <typeparam name="TCapability">The capability: <c>Incident</c>.</typeparam>
internal sealed class ExclusiveMigrationSteps<TCapability>(
    LeasedCapability<TCapability> capability,
    HostProcess process,
    IDatabaseCredentials credentials,
    ILogger<CapabilityLeases> log,
    TimeProvider time) : IExclusiveMigrationSteps<TCapability>
    where TCapability : Capability
{
    private readonly StepZero _stepZero = new(process, credentials, log, time);

    public Task RunAsync(CancellationToken cancellationToken) => _stepZero.RunAsync(capability, cancellationToken);
}
