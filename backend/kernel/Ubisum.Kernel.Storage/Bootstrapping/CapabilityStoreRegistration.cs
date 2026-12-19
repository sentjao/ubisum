using JasperFx;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Registers a capability's Marten store under its marker (Kernel spec 5.6, item 1): Marten's separate store on the
/// capability's pooled data source, its automatic migrations off (11.1, rule 2). Called by <c>AddCapability</c>
/// (plan row 1.11) with the marker the capability's class names.
/// </summary>
public static class CapabilityStoreRegistration
{
    /// <summary>
    /// The section is read here, at registration, so a section that cannot be used refuses the start before anything
    /// runs. A marker registered twice — two capabilities naming one marker — is refused too.
    /// </summary>
    /// <typeparam name="TStore">The capability's own marker: <c>IIncidentStore : ICapabilityStore</c>.</typeparam>
    /// <param name="services">The host's services.</param>
    /// <param name="capability">The capability's name as in its IDs (2.5).</param>
    /// <param name="section">The capability's database section.</param>
    public static IServiceCollection AddCapabilityStore<TStore>(
        this IServiceCollection services,
        string capability,
        IConfigurationSection section)
        where TStore : class, ICapabilityStore
    {
        ArgumentNullException.ThrowIfNull(services);
        var database = DatabaseSettings.Read(capability, section);
        ThrowIfUnsupported(database);
        ThrowIfRegistered<TStore>(services);

        services.AddKeyedSingleton(typeof(TStore), (_, _) => CapabilityDataSources.Create(database));
        services.AddMartenStore<TStore>(provider => StoreOptionsFor<TStore>(provider));
        return services;
    }

    private static StoreOptions StoreOptionsFor<TStore>(IServiceProvider provider)
        where TStore : class, ICapabilityStore
    {
        var options = new StoreOptions();
        options.Connection(provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore)).Pooled);
        options.AutoCreateSchemaObjects = AutoCreate.None;
        return options;
    }

    private static void ThrowIfUnsupported(CapabilityDatabase database)
    {
        var unsupported = DataSourcePlan.FindUnsupported(database);
        if (unsupported is not null)
        {
            throw new InvalidDatabaseSettingsException(unsupported);
        }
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
