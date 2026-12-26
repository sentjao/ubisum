using System.Globalization;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Orleans.Serialization;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>
/// One silo in memory over one capability's database, on a PostgreSQL 18 of its own (<see cref="PostgreSqlServer"/>),
/// for all the tests of a class; they keep apart by their own counters.
/// </summary>
public sealed class CounterSilo : IAsyncLifetime
{
    private readonly PostgreSqlServer _server = new();

    private IHost? _host;

    public IServiceProvider Services => _host!.Services;

    public async ValueTask InitializeAsync()
    {
        await _server.InitializeAsync();
        var database = await _server.CreateCapabilityAsync("counter-one");
        _host = LocalSilo.Build(Register);
        await database.CreateTablesAsync(Services.GetRequiredService<ICounterStore>());
        await GuaranteeTests<ICounterStore>.AddCommitFaultAsync(database);
        await _host.StartAsync(TestContext.Current.CancellationToken);
    }

    public async ValueTask DisposeAsync()
    {
        if (_host is not null)
        {
            await _host.StopAsync(CancellationToken.None);
            _host.Dispose();
        }

        await _server.DisposeAsync();
    }

    private void Register(IServiceCollection services)
    {
        services
            .AddCapabilityStore<ICounterStore>(Section())
            .ConfigureMarten<ICounterStore>(GuaranteeTests<ICounterStore>.DeclareCounterIn)
            .AddInputRunner<ICounterStore>()
            .AddSingleton<CounterDeciders>();
        services.AddSerializer(serializer => serializer.AddJsonSerializer(IsKitBody, WireJson.Options));
    }

    /// <summary>The kit's bodies live in Ubisum.Kernel.Testing, no Contracts assembly, so the calls' own rule passes them by.</summary>
    private static bool IsKitBody(Type type) => type == typeof(RaiseCounter) || type == typeof(Counted);

    private IConfigurationSection Section() =>
        new ConfigurationBuilder()
            .AddInMemoryCollection(new Dictionary<string, string?>
            {
                ["Database:Server"] = _server.Host,
                ["Database:Port"] = _server.Port.ToString(CultureInfo.InvariantCulture),
                ["Database:Authentication"] = "Password",
                ["Database:Password"] = PostgreSqlServer.Password,
            })
            .Build()
            .GetSection("Database");
}
