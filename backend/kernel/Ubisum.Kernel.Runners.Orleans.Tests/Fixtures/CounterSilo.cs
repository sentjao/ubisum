using System.Globalization;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Npgsql;
using Orleans.Serialization;
using Testcontainers.PostgreSql;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>
/// One silo in memory over one PostgreSQL 18 (Testcontainers) for all the tests of a class; they keep apart by their own
/// counters. The runtime role owns the database - enough to make the store's tables, as in the runner steps' tests.
/// </summary>
public sealed class CounterSilo : IAsyncLifetime
{
    private const string _password = "grains-test";

    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    private IHost? _host;

    public IServiceProvider Services => _host!.Services;

    public async ValueTask InitializeAsync()
    {
        await _container.StartAsync(TestContext.Current.CancellationToken);
        await ExecuteAsync($"CREATE ROLE id_counter_one LOGIN PASSWORD '{_password}'");
        await ExecuteAsync("CREATE DATABASE ubisum_counter_one OWNER id_counter_one");
        _host = LocalSilo.Build(Register);
        await Services.GetRequiredService<ICounterStore>()
            .Storage.ApplyAllConfiguredChangesToDatabaseAsync(JasperFx.AutoCreate.CreateOrUpdate);
        await _host.StartAsync(TestContext.Current.CancellationToken);
    }

    public async ValueTask DisposeAsync()
    {
        if (_host is not null)
        {
            await _host.StopAsync(CancellationToken.None);
            _host.Dispose();
        }

        await _container.DisposeAsync();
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
                ["Database:Server"] = _container.Hostname,
                ["Database:Port"] = _container.GetMappedPublicPort(PostgreSqlBuilder.PostgreSqlPort)
                    .ToString(CultureInfo.InvariantCulture),
                ["Database:Authentication"] = "Password",
                ["Database:Password"] = _password,
            })
            .Build()
            .GetSection("Database");

    private async Task ExecuteAsync(string sql)
    {
        await using var connection = new NpgsqlConnection(
            new NpgsqlConnectionStringBuilder(_container.GetConnectionString()) { Pooling = false }.ConnectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(TestContext.Current.CancellationToken);
    }
}
