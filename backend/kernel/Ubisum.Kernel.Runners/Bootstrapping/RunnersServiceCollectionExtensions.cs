using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.DependencyInjection.Extensions;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>Registers a capability's runner steps (Kernel spec 4.3), called by Hosting's <c>AddCapability</c>.</summary>
public static class RunnersServiceCollectionExtensions
{
    /// <summary>
    /// The capability's <see cref="InputRunner{TStore}"/>, once however often it is asked for. The store must be
    /// registered too (<c>AddCapabilityStore&lt;TStore&gt;</c>).
    /// </summary>
    /// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
    public static IServiceCollection AddInputRunner<TStore>(this IServiceCollection services)
        where TStore : class, ICapabilityStore
    {
        ArgumentNullException.ThrowIfNull(services);
        services.TryAddSingleton<InputRunner<TStore>>();
        return services;
    }
}
