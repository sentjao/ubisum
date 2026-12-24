using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Http;
using Microsoft.AspNetCore.Routing;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Orleans;
using Ubisum.Kernel.Hosting;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// The routes of a host's capabilities with grains, mapped by one explicit line in its <c>Program.cs</c> (Kernel spec
/// 1.10; the author, 23.12), as the platform's probes are:
/// <code>
/// app.MapKernelProbes();
/// app.MapKernelRelays();
/// </code>
/// </summary>
public static class KernelRelaysExtensions
{
    /// <summary>
    /// Asks every <see cref="GrainCapability{TStore}"/> of the host for its links and maps each as a <c>POST</c> inside
    /// the one group <c>/internal</c>. The group's fallback answers a route this version does not know with 503, not
    /// 404: its caller may be of a newer version (9.2).
    /// </summary>
    /// <param name="endpoints">The host's application: <c>WebApplication</c>.</param>
    /// <exception cref="InvalidOperationException">
    /// A link breaks a rule of 1.10, named with its path; the host has no capability with grains; the line is there twice.
    /// </exception>
    public static IEndpointRouteBuilder MapKernelRelays(this IEndpointRouteBuilder endpoints)
    {
        ArgumentNullException.ThrowIfNull(endpoints);
        var services = endpoints.ServiceProvider;
        SetMapped(services);

        var maps = services.GetServices<Capability>()
            .OfType<IGrainCapability>()
            .Select(capability => (Capability: capability, Links: capability.ReadRelays().HttpLinks))
            .ToList();
        ThrowIfRefused([.. maps.SelectMany(map => map.Links)]);

        var group = endpoints.MapGroup(HttpLinkRules.InternalPrefix);
        var grains = services.GetRequiredService<IGrainFactory>();
        var log = services.GetRequiredService<ILogger<RelayMap>>();
        foreach (var (capability, links) in maps)
        {
            MapLinks(group, links, link => link.MakeRelay(capability.AdmissionIn(services), grains, log));
        }

        MapUnknownRoutes(group, log);
        return endpoints;
    }

    /// <summary>
    /// The check that the host has its line, once per host, before every other service of the host's: without the line no
    /// lease is taken and nothing is migrated.
    /// </summary>
    internal static void AddRelayRoutesCheck(this IServiceCollection services)
    {
        if (services.Any(descriptor => descriptor.ServiceType == typeof(RelayRoutes)))
        {
            return;
        }

        services.AddSingleton<RelayRoutes>();
        services.Insert(0, ServiceDescriptor.Singleton<IHostedService, RelayRoutesCheck>());
    }

    private static void SetMapped(IServiceProvider services)
    {
        var routes = services.GetService<RelayRoutes>() ?? throw new InvalidOperationException(
            "app.MapKernelRelays() in a host without a capability with grains: there is nothing to map (Kernel spec 1.10)");
        routes.SetMapped();
    }

    private static void ThrowIfRefused(IReadOnlyCollection<HttpLink> links)
    {
        if (HttpLinkRules.FindRefusal(links) is { } refusal)
        {
            throw new InvalidOperationException(refusal);
        }
    }

    private static void MapLinks(IEndpointRouteBuilder group, IEnumerable<HttpLink> links, Func<HttpLink, RequestDelegate> makeRelay)
    {
        foreach (var link in links)
        {
            group.MapPost(link.Path, makeRelay(link));
        }
    }

    /// <summary>Every other path of the group; the default pattern of a fallback would leave out a path with a dot.</summary>
    private static void MapUnknownRoutes(IEndpointRouteBuilder group, ILogger log) =>
        group.MapFallback("{*path}", http =>
        {
            log.UnknownRouteWarning(http.Request.Path);
            return InternalProblem.UnknownRoute.ExecuteAsync(http);
        });
}
