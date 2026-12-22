using System.Net;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Hosting;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>What a probe was answered: the status code and the body.</summary>
internal sealed record ProbeAnswer(HttpStatusCode Status, string Body)
{
    public static readonly ProbeAnswer Yes = new(HttpStatusCode.OK, "Healthy");
    public static readonly ProbeAnswer No = new(HttpStatusCode.ServiceUnavailable, "Unhealthy");
}

/// <summary>
/// A web host as a host's <c>Program.cs</c> makes it — <c>AddCapability</c>, then <c>MapKernelProbes</c> — on a free
/// port of this machine, asked over HTTP as the platform asks. Its lease service is taken out: nothing opens a
/// connection, so no database is needed.
/// </summary>
internal sealed class ProbedHost : IAsyncDisposable
{
    private readonly WebApplication _app;
    private readonly HttpClient _platform = new();

    private ProbedHost(WebApplication app) => _app = app;

    /// <summary>A host of the capability <see cref="Incident"/>; <paramref name="also"/> adds to its services.</summary>
    public static ProbedHost OfIncident(Action<IServiceCollection>? also = null)
    {
        var builder = WebBuilder();
        builder.Configuration.AddInMemoryCollection(HostSettings.With(HostSettings.DatabaseSection("incident")));
        builder.AddCapability<Incident>();
        builder.Services.Remove(builder.Services.Single(descriptor => descriptor.ImplementationType == typeof(CapabilityLeases)));
        also?.Invoke(builder.Services);
        var app = builder.Build();
        app.MapKernelProbes();
        return new ProbedHost(app);
    }

    /// <summary>A web host's builder with nothing but Kestrel and the routing.</summary>
    public static WebApplicationBuilder WebBuilder()
    {
        var builder = WebApplication.CreateEmptyBuilder(new WebApplicationOptions());
        builder.WebHost.UseKestrelCore().UseUrls("http://127.0.0.1:0");
        builder.Services.AddRoutingCore();
        return builder;
    }

    public Task StartAsync() => _app.StartAsync(TestContext.Current.CancellationToken);

    /// <summary>The platform's stop as far as <c>ApplicationStopping</c>: no service is stopped yet, so the port is still open.</summary>
    public void BeginStopping() => _app.Lifetime.StopApplication();

    public async Task<ProbeAnswer> AskAsync(string path)
    {
        using var response = await _platform.GetAsync(new Uri(_app.Urls.Single() + path), TestContext.Current.CancellationToken);
        return new ProbeAnswer(response.StatusCode, await response.Content.ReadAsStringAsync(TestContext.Current.CancellationToken));
    }

    public async ValueTask DisposeAsync()
    {
        _platform.Dispose();
        await _app.DisposeAsync();
    }
}

/// <summary>The test's action once every service has started and before the host's <c>ApplicationStarted</c>.</summary>
internal sealed class BeforeStarted(Func<Task> action) : IHostedLifecycleService
{
    public Task StartingAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StartAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StartedAsync(CancellationToken cancellationToken) => action();

    public Task StoppingAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StoppedAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}
