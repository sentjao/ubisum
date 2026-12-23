using System.Net;
using System.Net.Sockets;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Orleans.Hosting;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>One silo in memory, a cluster of its own, with our grain calls registered.</summary>
internal static class LocalSilo
{
    /// <summary>The host, not started, with what the test registers in <paramref name="register"/>.</summary>
    public static IHost Build(Action<IServiceCollection> register)
    {
        var builder = Host.CreateEmptyApplicationBuilder(null);
        builder.Logging.SetMinimumLevel(LogLevel.Warning);
        builder.Services.AddGrainCalls();
        register(builder.Services);
        builder.UseOrleans(silo => silo.UseLocalhostClustering(FreePort(), FreePort()));
        return builder.Build();
    }

    private static int FreePort()
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        return ((IPEndPoint)listener.LocalEndpoint).Port;
    }
}
