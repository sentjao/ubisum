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
/// <see cref="ProcessedMessages{TStore}"/>, its <see cref="StateSnapshots{TStore}"/> (5.3), which read rows by the storage
/// map's named queries, and the map's tables, each with its <see cref="ITableWriter{TRow}"/>, all of them in its
/// <see cref="TableWriters{TStore}"/> (5.4). Called by <c>AddCapability</c> (plan row 1.11) with the marker the
/// capability's class names.
/// </summary>
public static class StorageServiceCollectionExtensions
{
    /// <summary>A capability without tables of its own: the overload below, with an empty storage map.</summary>
    /// <typeparam name="TStore">The capability's own marker, which names its capability: <c>IIncidentStore</c>.</typeparam>
    /// <param name="services">The host's services.</param>
    /// <param name="section">The capability's database section.</param>
    public static IServiceCollection AddCapabilityStore<TStore>(
        this IServiceCollection services,
        IConfigurationSection section)
        where TStore : class, ICapabilityStore =>
        services.AddCapabilityStore<TStore>(section, _ => { });

    /// <summary>
    /// The section and the storage map are read here, at registration, so one that cannot be used refuses the start before
    /// anything runs. A marker registered twice is refused too. The Entra token's credentials are Azure's managed identities
    /// (<see cref="ManagedIdentityCredentials"/>) unless <see cref="IDatabaseCredentials"/> is already registered.
    /// </summary>
    /// <typeparam name="TStore">The capability's own marker, which names its capability: <c>IIncidentStore</c>.</typeparam>
    /// <param name="services">The host's services.</param>
    /// <param name="section">The capability's database section.</param>
    /// <param name="storage">Declares the capability's storage (5.4); called once, here.</param>
    public static IServiceCollection AddCapabilityStore<TStore>(
        this IServiceCollection services,
        IConfigurationSection section,
        Action<StorageMap> storage)
        where TStore : class, ICapabilityStore
    {
        ArgumentNullException.ThrowIfNull(services);
        ArgumentNullException.ThrowIfNull(storage);
        var database = DatabaseSettings.Read(TStore.Capability, section);
        ThrowIfRegistered<TStore>(services);
        var map = new StorageMap();
        storage(map);

        services.TryAddSingleton<IDatabaseCredentials, ManagedIdentityCredentials>();
        services.AddKeyedSingleton(
            typeof(TStore),
            (provider, _) => CapabilityDataSources.Create(database, provider.GetRequiredService<IDatabaseCredentials>()));
        services.AddMartenStore<TStore>(provider => StoreOptionsFor<TStore>(provider, map));
        services.TryAddSingleton(TimeProvider.System);
        services.AddSingleton<UnitOfWorkExecutor<TStore>>();
        services.AddSingleton<ProcessedMessages<TStore>>();
        services.AddSingleton(provider => new StateSnapshots<TStore>(
            provider.GetRequiredService<TStore>(),
            provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore)),
            map.Queries));
        services.AddSingleton(provider => new TableWriters<TStore>(
            map.Tables,
            provider.GetRequiredService<TStore>().Options.DatabaseSchemaName));
        foreach (var table in map.Tables)
        {
            table.AddWriter<TStore>(services);
        }

        return services;
    }

    private static StoreOptions StoreOptionsFor<TStore>(IServiceProvider provider, StorageMap map)
        where TStore : class, ICapabilityStore
    {
        var options = new StoreOptions();
        options.Connection(provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore)).Pooled);
        options.AutoCreateSchemaObjects = AutoCreate.None;
        ProcessedTable.DeclareIn(options);
        foreach (var table in map.Tables)
        {
            options.Storage.ExtendedSchemaObjects.Add(table.DefinitionIn(options.DatabaseSchemaName));
        }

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
