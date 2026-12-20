using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// One capability's post-lease steps (Kernel spec 4.11, the handover, step 5; row 1.12c, point 2 — the author's design,
/// 20.12): Lease's <see cref="IExclusiveMigrationSteps"/>, found by the capability's type. One open-generic registration
/// per host serves every capability; a test overrides one capability's steps by a closed registration, which Microsoft
/// DI prefers to the open generic, whatever the order.
/// </summary>
/// <typeparam name="TCapability">The capability whose steps they are: <c>Incident</c>.</typeparam>
internal interface IExclusiveMigrationSteps<TCapability> : IExclusiveMigrationSteps
    where TCapability : Capability;
