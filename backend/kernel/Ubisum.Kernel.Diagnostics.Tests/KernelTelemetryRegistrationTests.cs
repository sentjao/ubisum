using System.Diagnostics;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using OpenTelemetry.Trace;

namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>OpenTelemetry's registration (Kernel spec 8.2, 8.3).</summary>
[Collection(TelemetryCollection.Name)]
public sealed class KernelTelemetryRegistrationTests
{
    private static IHost Host(params (string Key, string Value)[] settings)
    {
        // A host's own builder, as Program.cs makes it: its defaults read Logging:LogLevel from the configuration.
        var builder = Microsoft.Extensions.Hosting.Host.CreateApplicationBuilder(new HostApplicationBuilderSettings { Args = [] });
        builder.Configuration.AddInMemoryCollection(settings.Select(s => KeyValuePair.Create(s.Key, (string?)s.Value)));  // as appsettings
        builder.AddKernelTelemetry();
        return builder.Build();
    }

    private static ILogger Logger(IHost host, string category) =>
        host.Services.GetRequiredService<ILoggerFactory>().CreateLogger(category);

    [Fact]
    public void Ours_at_Information()
    {
        using var host = Host();

        Assert.True(Logger(host, "Ubisum.DeviceConnectivity.DeviceGrain").IsEnabled(LogLevel.Information));
        Assert.False(Logger(host, "Ubisum.DeviceConnectivity.DeviceGrain").IsEnabled(LogLevel.Debug));
    }

    [Theory]
    [InlineData("Microsoft.AspNetCore.Hosting.Diagnostics")]
    [InlineData("Orleans.Runtime.Silo")]
    [InlineData("Wolverine.Runtime.WolverineRuntime")]
    [InlineData("Marten.IDocumentStore")]
    [InlineData("Npgsql.Command")]
    public void The_libraries_at_Warning(string category)
    {
        using var host = Host();

        Assert.False(Logger(host, category).IsEnabled(LogLevel.Information));
        Assert.True(Logger(host, category).IsEnabled(LogLevel.Warning));
    }

    [Fact]
    public void The_hosts_life_cycle_at_Information() // 8.3 item 1: start, stop
    {
        using var host = Host();

        Assert.True(Logger(host, "Microsoft.Hosting.Lifetime").IsEnabled(LogLevel.Information));
    }

    [Fact]
    public void A_setting_overrides_a_default() // 8.3 item 2: Logging:LogLevel in appsettings
    {
        using var host = Host(("Logging:LogLevel:Wolverine", "Debug"));

        Assert.True(Logger(host, "Wolverine.Runtime.WolverineRuntime").IsEnabled(LogLevel.Debug));
    }

    [Fact]
    public void The_Kernels_spans_are_traced()
    {
        using var host = Host();
        _ = host.Services.GetRequiredService<TracerProvider>();

        using var activity = KernelTelemetry.StartHandling("device-connectivity", Samples.Input);

        Assert.NotNull(activity);
        Assert.True(activity.Recorded);
    }
}
