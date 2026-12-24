using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Relays;

/// <summary>A <see cref="GrainCapability{TStore}"/> as the mapping of the routes sees it, whatever its store.</summary>
internal interface IGrainCapability
{
    /// <summary>The capability's links, declared into a new map.</summary>
    RelayMap ReadRelays();

    /// <summary>The capability's own gate, from the host's services.</summary>
    ICapabilityAdmission AdmissionIn(IServiceProvider services);
}
