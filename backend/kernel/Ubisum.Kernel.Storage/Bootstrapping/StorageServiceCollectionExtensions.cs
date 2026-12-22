using JasperFx;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.DependencyInjection.Extensions;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Registers a capability's Marten store under its marker (Kernel spec 5.6, item 1): Marten's separate store on the
/// capability's pooled data source, its automatic migrations off (11.1, rule 2), the Kernel's processed table among its
/// schema objects (4.5), its <see cref="UnitOfWorkExecutor{TStore}"/> (5.2), its
/// <see cref="ProcessedMessages{TStore}"/> and its <see cref="StateSnapshots{TStore}"/> (5.3). Called by <c>AddCapability</c> (plan row 1.11) with the marker the
/// capability's class names.
/// </summary>
public static class StorageServiceCollectionExtensions
{
    /// <summary>
    /// The section is read here, at registration, so a section that cannot be used refuses the start before anything
    /// runs. A marker registered twice is refused too. The Entra token's credentials are Azure's managed identities
    /// (<see cref="ManagedIdentityCredentials"/>) unless <see cref="IDatabaseCredentials"/> is already registered.
    /// </summary>
    /// <typeparam name="TStore">The capability's own marker, which names its capability: <c>IIncidentStore</c>.</typeparam>
    /// <param name="services">The host's services.</param>
    /// <param name="section">The capability's database section.</param>
    public static IServiceCollection AddCapabilityStore<TStore>(
        this IServiceCollection services,
        IConfigurationSection section)
        where TStore : class, ICapabilityStore
    {
        ArgumentNullException.ThrowIfNull(services);
        var database = DatabaseSettings.Read(TStore.Capability, section);
        ThrowIfRegistered<TStore>(services);

        services.TryAddSingleton<IDatabaseCredentials, ManagedIdentityCredentials>();
        services.AddKeyedSingleton(
            typeof(TStore),
            (provider, _) => CapabilityDataSources.Create(database, provider.GetRequiredService<IDatabaseCredentials>()));
        services.AddMartenStore<TStore>(provider => StoreOptionsFor<TStore>(provider));
        services.TryAddSingleton(TimeProvider.System);
        services.AddSingleton<UnitOfWorkExecutor<TStore>>();
        services.AddSingleton<ProcessedMessages<TStore>>();
        services.AddSingleton(provider => new StateSnapshots<TStore>(
            provider.GetRequiredService<TStore>(),
            provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore))));
        return services;
    }

    private static StoreOptions StoreOptionsFor<TStore>(IServiceProvider provider)
        where TStore : class, ICapabilityStore
    {
        var options = new StoreOptions();
        options.Connection(provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore)).Pooled);
        options.AutoCreateSchemaObjects = AutoCreate.None;
        ProcessedTable.DeclareIn(options);
        return options;
    }

    private static void ThrowIfRegistered<TStore>(IServiceCollection services)
    {
        if (services.Any(descriptor => descriptor.IsKeyedService && Equals(descriptor.ServiceKey, typeof(TStore))))
        {
            throw new InvalidOperationException(
                $"The store {typeof(TStore).Name} is registered twice: each capability names a marker of its own " +
                "(Kernel spec 5.6, item 1)");
        }
    }
}
