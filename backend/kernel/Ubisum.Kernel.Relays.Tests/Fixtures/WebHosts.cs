using System.Net;
using System.Net.Sockets;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Hosting;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Orleans.Hosting;
using Ubisum.Kernel.Hosting;
using Ubisum.Kernel.Runners.Orleans;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>A web host's builder as a host's <c>Program.cs</c> makes one, on a free port, with a silo of its own in memory.</summary>
internal static class WebHosts
{
    public static WebApplicationBuilder Builder()
    {
        var builder = WebApplication.CreateEmptyBuilder(new WebApplicationOptions());
        builder.WebHost.UseKestrelCore().UseUrls("http://127.0.0.1:0");
        builder.Services.AddRoutingCore();
        builder.Services.AddGrainCalls();
        builder.UseOrleans(silo => silo.UseLocalhostClustering(FreePort(), FreePort()));
        builder.Configuration.AddInMemoryCollection(
        [
            new("KERNEL_GENERATION", "20261216T0700000000000Z"),
            new("KERNEL_REVISION", "core--g1"),
            new("CONTAINER_APP_REVISION", "core--g1"),
            new("KERNEL_APP_VERSION", "1.0.0"),
        ]);
        return builder;
    }

    /// <summary>The capability with a database section no test connects to.</summary>
    public static WebApplicationBuilder With<TCapability>(this WebApplicationBuilder builder)
        where TCapability : Capability, new()
    {
        var database = $"Capabilities:{new TCapability().Name}:Database";
        builder.Configuration.AddInMemoryCollection(
        [
            new($"{database}:Server", "nowhere.invalid"),
            new($"{database}:Authentication", "Password"),
            new($"{database}:Password", "secret"),
            new($"{database}:Ddl:Password", "ddl-secret"),
        ]);
        builder.AddCapability<TCapability>();
        return builder;
    }

    /// <summary>Takes out Hosting's lease service, internal to it: nothing opens a connection, and a test opens the gates.</summary>
    public static WebApplicationBuilder WithoutLeases(this WebApplicationBuilder builder)
    {
        builder.Services.Remove(builder.Services.Single(descriptor => descriptor.ImplementationType?.Name == "CapabilityLeases"));
        return builder;
    }

    private static int FreePort()
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        return ((IPEndPoint)listener.LocalEndpoint).Port;
    }
}
