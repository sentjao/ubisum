using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The host's process, read once, at the first <c>AddCapability</c> (Kernel spec 4.11, "The generation"; the reaper,
/// item 4; the author, 19.12): its generation, its replica's name and its start number, drawn there at random — so
/// that each start of a process is told apart from its replica's earlier ones.
/// </summary>
/// <param name="Generation">The replica's own generation.</param>
/// <param name="ReplicaName">The platform's replica name, or the machine's.</param>
/// <param name="StartNumber">Drawn at random at the process's start.</param>
internal sealed record HostProcess(OwnGeneration Generation, string ReplicaName, uint StartNumber)
{
    /// <summary>The process read from the host's configuration; refused by <see cref="InvalidGenerationSettingsException"/>.</summary>
    public static HostProcess Read(IConfiguration configuration, string machineName, uint startNumber) =>
        new(
            GenerationSettings.Read(configuration),
            GenerationSettings.ReadReplicaName(configuration, machineName),
            startNumber);

    /// <summary>The process's identity on a capability's connections: the reaper's <c>me</c> (5.9 item 5).</summary>
    public ProcessIdentity IdentityOn(string capability) => ProcessIdentity.Of(capability, StartNumber, ReplicaName);
}
