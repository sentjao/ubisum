using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Hosting;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// A capability with grains (Kernel spec 1.9; the author, 23.12): it also says which message goes to which grain.
/// <code>
/// public sealed class Incident : GrainCapability&lt;IIncidentStore&gt;
/// {
///     protected override void Relays(RelayMap relays) =>
///         relays.Http&lt;OwnerDecision, IDeviceIncidentGrain&gt;(
///             path: "/incidents/decide", current: OwnerDecisionVersions.Current,
///             key: m => m.Body.DeviceId, call: (grain, m) => grain.DecideAsync(m));
/// }
/// </code>
/// Its host maps the routes by one line, <see cref="KernelRelaysExtensions.MapKernelRelays"/>, and does not start
/// without it.
/// </summary>
/// <typeparam name="TStore">The capability's own marker: <c>IIncidentStore</c>.</typeparam>
public abstract class GrainCapability<TStore> : Capability<TStore>, IGrainCapability
    where TStore : class, ICapabilityStore
{
    /// <summary>Declares the capability's links (1.10). Called once, as the host maps its routes.</summary>
    /// <param name="relays">The map to fill; it is read right after and never kept.</param>
    protected abstract void Relays(RelayMap relays);

    /// <summary>The check that the host has mapped the routes.</summary>
    protected sealed override void AddKindServices(IServiceCollection services) => services.AddRelayRoutesCheck();

    RelayMap IGrainCapability.ReadRelays()
    {
        var relays = new RelayMap(Name);
        Relays(relays);
        return relays;
    }

    ICapabilityAdmission IGrainCapability.AdmissionIn(IServiceProvider services) =>
        services.GetRequiredService<ICapabilityAdmission<TStore>>();
}
