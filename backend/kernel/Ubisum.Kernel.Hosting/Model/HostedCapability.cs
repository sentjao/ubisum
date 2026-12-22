using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability as the host's lease service runs it (Kernel spec 4.11): its databases and store, its own post-lease
/// steps (row 1.12c, point 2) and its gate (row 1.13). Two records, not one: the steps take the capability's databases,
/// so the databases cannot hold the steps.
/// </summary>
/// <param name="Capability">Its databases and store.</param>
/// <param name="Steps">Its post-lease steps, under its exclusive lock.</param>
/// <param name="Admission">Its gate: the lease's run opens it, the host's stop closes it.</param>
internal sealed record HostedCapability(LeasedCapability Capability, IExclusiveMigrationSteps Steps, CapabilityAdmission Admission)
{
    /// <summary>The capability's name, as its lines name it.</summary>
    public string Name => Capability.Name;
}
