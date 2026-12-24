using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The one point where a capability joins a host (Kernel spec 1.9): the common base of every capability, which derives
/// from <see cref="Capability{TStore}"/> only. A host finds its capabilities as <c>IEnumerable&lt;Capability&gt;</c>.
/// Its members come one by one, each with the first code that uses it (the author, 19.12): the first version holds only
/// the capability's name and its store.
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
    /// What a kind of capability adds to its host beside its store, gate and lease (plan row 1.18b): nothing here;
    /// <c>GrainCapability</c>, in <c>Ubisum.Kernel.Relays</c>, adds the check of its routes. Only the Kernel's own kinds
    /// override it, and seal it: a capability only declares. Called once per capability.
    /// </summary>
    /// <param name="services">The host's services.</param>
    protected internal virtual void AddKindServices(IServiceCollection services)
    {
    }

    /// <summary>Registers the capability's store from its database section, through Storage's <c>AddCapabilityStore</c>.</summary>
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
/// public sealed class Incident : Capability&lt;IIncidentStore&gt; { }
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

    /// <summary>Known here without reflection: the class names <typeparamref name="TStore"/>.</summary>
    internal sealed override void AddStore(IServiceCollection services, IConfigurationSection database) =>
        services.AddCapabilityStore<TStore>(database);

    internal sealed override CapabilityAdmission AddAdmission(IServiceCollection services)
    {
        var admission = new CapabilityAdmission<TStore>(Name);
        services.AddSingleton<ICapabilityAdmission<TStore>>(admission);
        return admission;
    }

    internal sealed override IDocumentStore StoreIn(IServiceProvider services) => services.GetRequiredService<TStore>();
}
