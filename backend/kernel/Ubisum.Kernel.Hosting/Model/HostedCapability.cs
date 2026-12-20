using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability as the host's lease service runs it (Kernel spec 4.11): its databases and store, and its own post-lease
/// steps (row 1.12c, point 2). Two records, not one: the steps take the capability's databases, so the databases cannot
/// hold the steps.
/// </summary>
/// <param name="Capability">Its databases and store.</param>
/// <param name="Steps">Its post-lease steps, under its exclusive lock.</param>
internal sealed record HostedCapability(LeasedCapability Capability, IExclusiveMigrationSteps Steps)
{
    /// <summary>The capability's name, as its lines name it.</summary>
    public string Name => Capability.Name;
}
