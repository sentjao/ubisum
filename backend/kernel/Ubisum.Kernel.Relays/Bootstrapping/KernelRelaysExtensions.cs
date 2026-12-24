using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Http;
using Microsoft.AspNetCore.Routing;
using Microsoft.Extensions.DependencyInjection;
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
    /// Links break the rules of 1.10, each named with its path; the host has no capability with grains.
    /// </exception>
    public static IEndpointRouteBuilder MapKernelRelays(this IEndpointRouteBuilder endpoints)
    {
        ArgumentNullException.ThrowIfNull(endpoints);
        var services = endpoints.ServiceProvider;
        var maps = ReadMaps(services);
        ThrowIfInvalid([.. maps.SelectMany(map => map.Links)]);

        var group = endpoints.MapGroup(HttpLinkValidator.InternalPrefix);
        var grains = services.GetRequiredService<IGrainFactory>();
        var log = services.GetRequiredService<ILogger<RelayMap>>();
        foreach (var (capability, links) in maps)
        {
            MapLinks(group, links, link => link.MakeRelay(capability.AdmissionIn(services), grains, log));
        }

        MapUnknownRoutes(group, log);
        return endpoints;
    }

    /// <summary>The links of every capability with grains; a host without one has written the line by mistake.</summary>
    private static List<(IGrainCapability Capability, IReadOnlyList<HttpLink> Links)> ReadMaps(IServiceProvider services)
    {
        var maps = services.GetServices<Capability>()
            .OfType<IGrainCapability>()
            .Select(capability => (Capability: capability, Links: capability.ReadRelays().HttpLinks))
            .ToList();
        return maps.Count > 0
            ? maps
            : throw new InvalidOperationException(
                "app.MapKernelRelays() in a host without a capability with grains: there is nothing to map (Kernel spec 1.10)");
    }

    private static void ThrowIfInvalid(IReadOnlyCollection<HttpLink> links)
    {
        var errors = HttpLinkValidator.Validate(links);
        if (errors.Count > 0)
        {
            throw new InvalidOperationException(string.Join(Environment.NewLine, errors));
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
