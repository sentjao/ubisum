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
    private const string _password = "runners-test";

    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    public async ValueTask InitializeAsync()
    {
        await _container.StartAsync(TestContext.Current.CancellationToken);
        await ExecuteAsync($"CREATE ROLE id_counter_one LOGIN PASSWORD '{_password}'");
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

    /// <summary>Ends a connection's backend, as a failover does, and waits until it is gone.</summary>
    public Task EndBackendAsync(int backend) => ExecuteAsync($"select pg_terminate_backend({backend}, 10000)");

    /// <summary>Waits until the last thing the backend did is a commit; after a refused one it is a rollback.</summary>
    public Task WaitForCommitAsync(int backend) =>
        ExecuteAsync(
            $"""
             do $$ begin
                 while not exists (select from pg_stat_activity
                                   where pid = {backend} and state = 'idle' and query = 'COMMIT') loop
                     perform pg_sleep(0.01), pg_stat_clear_snapshot();
                 end loop;
             end $$
             """);

    /// <summary>Until the returned connection is disposed, whoever reads the capability's events waits.</summary>
    public async Task<IAsyncDisposable> LockEventsAsync()
    {
        var connection = await OpenAsync("ubisum_counter_one");
        await using var command = new NpgsqlCommand("begin; lock table public.mt_events in access exclusive mode", connection);
        await command.ExecuteNonQueryAsync(TestContext.Current.CancellationToken);
        return connection;
    }

    /// <summary>Waits until the backend waits for a lock, then cuts it by PostgreSQL's function <paramref name="cut"/>.</summary>
    public Task CutWhenBlockedAsync(int backend, string cut) =>
        ExecuteAsync(
            $"""
             do $$ begin
                 while cardinality(pg_blocking_pids({backend})) = 0 loop perform pg_sleep(0.01); end loop;
                 perform {cut}({backend});
             end $$
             """);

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
        await using var connection = await OpenAsync("postgres");
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(TestContext.Current.CancellationToken);
    }

    /// <summary>The superuser's own connection, outside the pools.</summary>
    private async Task<NpgsqlConnection> OpenAsync(string database)
    {
        var connection = new NpgsqlConnection(
            new NpgsqlConnectionStringBuilder(_container.GetConnectionString()) { Pooling = false, Database = database }
                .ConnectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        return connection;
    }
}
