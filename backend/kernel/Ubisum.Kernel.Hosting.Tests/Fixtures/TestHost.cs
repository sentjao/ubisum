using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Diagnostics.HealthChecks;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// A real Generic Host in this process, as a host's <c>Program.cs</c> makes it, with one capability on the test's
/// server: its generation and its database section in memory, under the keys Azure's variables would give; its lines
/// in <see cref="Log"/>. Each host draws its own start number, so two hosts here are two processes to the lease.
/// </summary>
internal sealed class TestHost(IHost host, ListLoggerProvider log) : IAsyncDisposable
{
    private static readonly TimeSpan _patience = TimeSpan.FromSeconds(30);

    public IHost Host => host;

    public ListLoggerProvider Log => log;

    /// <summary>A capability's gate, as its callers find it: by its store's marker.</summary>
    public ICapabilityAdmission<TStore> GateOf<TStore>()
        where TStore : class => host.Services.GetRequiredService<ICapabilityAdmission<TStore>>();

    /// <summary>What <c>/ready</c> would answer (10.4), asked without HTTP: this host has no port.</summary>
    public async Task<HealthStatus> ReadinessAsync()
    {
        var checks = host.Services.GetRequiredService<HealthCheckService>();
        var report = await checks.CheckHealthAsync(
            check => check.Tags.Contains(KernelProbesExtensions.ReadyTag),
            TestContext.Current.CancellationToken);
        return report.Status;
    }

    /// <summary>
    /// What <paramref name="look"/> sees at the host's own <c>StopApplication</c>, before any service hears of the stop;
    /// null while the stop has not been asked. Called before the start.
    /// </summary>
    public Func<T?> AtStopApplication<T>(Func<T> look)
        where T : struct
    {
        T? seen = null;
        host.Services.GetRequiredService<IHostApplicationLifetime>().ApplicationStopping.Register(() => seen = look());
        return () => seen;
    }

    /// <summary>
    /// A host of <typeparamref name="TCapability"/> in the generation <paramref name="stamp"/>.
    /// <paramref name="before"/> runs before <c>AddCapability</c>, as a line above it in <c>Program.cs</c>;
    /// <paramref name="settings"/> override the configuration's values (a null removes one).
    /// </summary>
    public static TestHost Of<TCapability>(
        PostgreSqlServer server,
        GenerationStamp stamp,
        Action<HostApplicationBuilder>? before = null,
        params (string Key, string? Value)[] settings)
        where TCapability : Capability, new()
    {
        var log = new ListLoggerProvider();
        var builder = Microsoft.Extensions.Hosting.Host.CreateEmptyApplicationBuilder(new HostApplicationBuilderSettings());
        builder.Configuration.AddInMemoryCollection(Settings(server, new TCapability().Name, stamp, settings));
        builder.Logging.SetMinimumLevel(LogLevel.Debug).AddProvider(log);
        before?.Invoke(builder);
        builder.AddCapability<TCapability>();
        return new TestHost(builder.Build(), log);
    }

    /// <summary>The revision's name our Bicep would derive from the stamp.</summary>
    public static string RevisionOf(GenerationStamp stamp) => $"core--g{stamp}".ToLowerInvariant();

    /// <summary>The capability's database section's key: <c>Capabilities:&lt;key&gt;:Database:&lt;name&gt;</c>.</summary>
    public static string DatabaseKey(string capability, string name) =>
        $"{CapabilitySection.DatabasePath(capability)}:{name}";

    public Task StartAsync() => host.StartAsync(TestContext.Current.CancellationToken);

    public Task StopAsync() => host.StopAsync(TestContext.Current.CancellationToken);

    /// <summary>Until the host has stopped by itself: its own <c>StopApplication</c>, then its whole stop.</summary>
    public async Task WaitForShutdownAsync()
    {
        using var patience = CancellationTokenSource.CreateLinkedTokenSource(TestContext.Current.CancellationToken);
        patience.CancelAfter(_patience);
        await host.WaitForShutdownAsync(patience.Token);
    }

    public async ValueTask DisposeAsync()
    {
        if (host is IAsyncDisposable disposable)
        {
            await disposable.DisposeAsync();
        }
        else
        {
            host.Dispose();
        }
    }

    // The generation as our Bicep and the platform set it; the section in the Password mode, for both roles.
    private static Dictionary<string, string?> Settings(
        PostgreSqlServer server,
        string capability,
        GenerationStamp stamp,
        (string Key, string? Value)[] overrides)
    {
        var settings = new Dictionary<string, string?>
        {
            [GenerationSettings.Stamp] = stamp.ToString(),
            [GenerationSettings.Revision] = RevisionOf(stamp),
            [GenerationSettings.PlatformRevision] = RevisionOf(stamp),
            [GenerationSettings.AppVersion] = "1.0.0",
            [GenerationSettings.ReplicaName] = "replica",
            [DatabaseKey(capability, "Server")] = server.Host,
            [DatabaseKey(capability, "Port")] = server.Port.ToString(System.Globalization.CultureInfo.InvariantCulture),
            [DatabaseKey(capability, "Authentication")] = "Password",
            [DatabaseKey(capability, "Password")] = PostgreSqlServer.Password,
            [DatabaseKey(capability, "Ddl:Password")] = PostgreSqlServer.Password,
        };
        foreach (var (key, value) in overrides)
        {
            settings[key] = value;
        }

        return settings;
    }
}
