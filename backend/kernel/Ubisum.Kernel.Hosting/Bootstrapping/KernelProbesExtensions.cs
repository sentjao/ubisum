using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Diagnostics.HealthChecks;
using Microsoft.AspNetCore.Routing;
using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Diagnostics;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The platform's probes (Kernel spec 10.4): Container Apps cannot see inside a process, so it asks over HTTP. A host
/// opens both paths by one explicit line in its <c>Program.cs</c> (the author, 22.12: "better explicit"):
/// <code>
/// app.MapKernelProbes();
/// </code>
/// </summary>
public static class KernelProbesExtensions
{
    /// <summary>The tag of a check <c>/ready</c> runs. Such a check reads a state in memory and never calls out.</summary>
    internal const string ReadyTag = "ready";

    /// <summary>
    /// Opens <c>/ready</c> (startup and readiness: "the start is done and we are not stopping") and <c>/alive</c>
    /// (liveness: the process answers, so no check runs). The answer is the status code and one word: 200
    /// <c>Healthy</c> or 503 <c>Unhealthy</c>. <c>/ready</c> never waits for the lease: a standby is ready.
    /// </summary>
    /// <param name="endpoints">The host's application: <c>WebApplication</c>.</param>
    /// <exception cref="InvalidOperationException">
    /// The host has no health checks: the first <c>AddCapability</c> registers <c>/ready</c>'s.
    /// </exception>
    public static IEndpointRouteBuilder MapKernelProbes(this IEndpointRouteBuilder endpoints)
    {
        ArgumentNullException.ThrowIfNull(endpoints);
        endpoints.MapHealthChecks(ProbePaths.Ready, new HealthCheckOptions { Predicate = check => check.Tags.Contains(ReadyTag) });
        endpoints.MapHealthChecks(ProbePaths.Alive, new HealthCheckOptions { Predicate = _ => false });
        return endpoints;
    }

    /// <summary>
    /// <c>/ready</c>'s check, Microsoft's own (the author, 22.12: "Let's use what is gifted"): healthy once the host's
    /// <c>ApplicationStarted</c> has fired and until its <c>ApplicationStopping</c> does. Every step of our start runs
    /// inside the host's start, and a failed one ends the process, so "started" means that all of them are done. Once
    /// per host: a second one of the same name is refused at the first question.
    /// </summary>
    internal static void AddReadinessCheck(this IServiceCollection services) =>
        services.AddHealthChecks().AddApplicationLifecycleHealthCheck(ReadyTag);
}
