using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Runners;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The one point where a capability joins a host (Kernel spec 1.9): the common base of every capability, which derives
/// from <see cref="Capability{TStore}"/> only. A host finds its capabilities as <c>IEnumerable&lt;Capability&gt;</c>.
/// Its members come one by one, each with the first code that uses it (the author, 19.12): so far the capability's name,
/// its store and what it keeps there.
/// </summary>
public abstract class Capability
{
    /// <summary>Only <see cref="Capability{TStore}"/> derives from it: a capability always names its store.</summary>
    private protected Capability()
    {
    }

    /// <summary>
    /// The capability's name as in its IDs (Kernel spec 2.5): <c>incident</c>, <c>device-connectivity</c>. Its
    /// telemetry name, configuration section and health check; its store's marker declares it.
    /// </summary>
    public abstract string Name { get; }

    /// <summary>
    /// Registers the capability's store from its database section, through Storage's <c>AddCapabilityStore</c>, and over
    /// it the runner steps, through Runners' <c>AddInputRunner</c>: a host that had to add them by a line of its own could
    /// forget it, and would learn it only from a grain's first message (the author, 27.12).
    /// </summary>
    internal abstract void AddStore(IServiceCollection services, IConfigurationSection database);

    /// <summary>
    /// Makes the capability's gate and registers it for its callers, by the store's marker and as the interface only
    /// (Kernel spec 4.11; the author, 22.12). The host, which alone opens and closes it, takes it from here.
    /// </summary>
    internal abstract CapabilityAdmission AddAdmission(IServiceCollection services);

    /// <summary>The capability's store, as the host's services built it: the start's migration applies its objects.</summary>
    internal abstract IDocumentStore StoreIn(IServiceProvider services);
}

/// <summary>
/// A capability, generic over its store's marker (Kernel spec 1.9, 5.6 item 1; the author, 19.12):
/// <code>
/// public sealed class Incident : Capability&lt;IIncidentStore&gt;
/// {
///     protected override void Storage(StorageMap map) =>
///         map.Table&lt;IncidentListRow&gt;("incident_list", t => t
///             .KeyColumn("incident_id", row => row.IncidentId)
///             .Column("opened_at", row => row.OpenedAt));
/// }
/// </code>
/// Each capability has exactly one database (HLD 9.1), so exactly one store, named once, in the class's declaration,
/// and checked by the compiler. Its name is the marker's, written once, in the marker.
/// </summary>
/// <typeparam name="TStore">The capability's own marker, which names its capability: <c>IIncidentStore</c>.</typeparam>
public abstract class Capability<TStore> : Capability
    where TStore : class, ICapabilityStore
{
    /// <summary>The marker's name (<see cref="ICapabilityStore.Capability"/>), never overridden.</summary>
    public sealed override string Name => TStore.Capability;

    /// <summary>
    /// Declares what the capability keeps in its database (Kernel spec 5.4): today its tables. Called once, as the host
    /// adds the capability. Abstract, so no capability forgets it: one that keeps nothing of its own has an empty body.
    /// </summary>
    /// <param name="map">The map to fill; it is read right after and never kept.</param>
    protected abstract void Storage(StorageMap map);

    /// <summary>Known here without reflection: the class names <typeparamref name="TStore"/>.</summary>
    internal sealed override void AddStore(IServiceCollection services, IConfigurationSection database)
    {
        services.AddCapabilityStore<TStore>(database, Storage);
        services.AddInputRunner<TStore>();
    }

    internal sealed override CapabilityAdmission AddAdmission(IServiceCollection services)
    {
        var admission = new CapabilityAdmission<TStore>(Name);
        services.AddSingleton<ICapabilityAdmission<TStore>>(admission);
        return admission;
    }

    internal sealed override IDocumentStore StoreIn(IServiceProvider services) => services.GetRequiredService<TStore>();
}
