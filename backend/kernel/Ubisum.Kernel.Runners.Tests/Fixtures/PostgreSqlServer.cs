using System.Globalization;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;
using Testcontainers.PostgreSql;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;
using Weasel.Core;

[assembly: AssemblyFixture(typeof(Ubisum.Kernel.Runners.Tests.PostgreSqlServer))]

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The capability the runner's tests run in; they keep apart by their own streams and IDs.</summary>
public interface ICounterStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "counter-one";
}

/// <summary>
/// One PostgreSQL 18 for the whole run (Testcontainers) with the one capability's database, its runtime role the owner —
/// enough for the tests to make the store's tables, as Storage's tests do.
/// </summary>
public sealed class PostgreSqlServer : IAsyncLifetime
{
    private const string Password = "runners-test";

    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    public async ValueTask InitializeAsync()
    {
        await _container.StartAsync(TestContext.Current.CancellationToken);
        await ExecuteAsync($"CREATE ROLE id_counter_one LOGIN PASSWORD '{Password}'");
        await ExecuteAsync("CREATE DATABASE ubisum_counter_one OWNER id_counter_one");
        await using var services = Services(new ServiceCollection().AddLogging());
        await services.GetRequiredService<ICounterStore>()
            .Storage.ApplyAllConfiguredChangesToDatabaseAsync(JasperFx.AutoCreate.CreateOrUpdate);
    }

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>The capability's store and its runner steps, over what the test registered (its log, its clock).</summary>
    public ServiceProvider Services(IServiceCollection services) =>
        services
            .AddCapabilityStore<ICounterStore>(Section())
            .ConfigureMarten<ICounterStore>(GuaranteeTests<ICounterStore>.DeclareCounterIn)
            .AddInputRunner<ICounterStore>()
            .BuildServiceProvider();

    private IConfigurationSection Section() =>
        new ConfigurationBuilder()
            .AddInMemoryCollection(new Dictionary<string, string?>
            {
                ["Database:Server"] = _container.Hostname,
                ["Database:Port"] = _container.GetMappedPublicPort(PostgreSqlBuilder.PostgreSqlPort)
                    .ToString(CultureInfo.InvariantCulture),
                ["Database:Authentication"] = "Password",
                ["Database:Password"] = Password,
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
