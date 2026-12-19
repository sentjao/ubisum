using System.Collections.Concurrent;
using Marten;
using Microsoft.Extensions.Configuration;
using Npgsql;
using Testcontainers.PostgreSql;

[assembly: AssemblyFixture(typeof(Ubisum.Kernel.Storage.Tests.PostgreSqlServer))]

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// One PostgreSQL 18 for the whole run (Testcontainers), shared by every test; each test makes its own capabilities
/// (<see cref="CreateCapabilityAsync"/>) — their own databases and roles — so the tests are apart and may run at once.
/// </summary>
public sealed class PostgreSqlServer : IAsyncLifetime
{
    public const string Password = "storage-test";

    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    private readonly ConcurrentDictionary<Type, Lazy<Task>> _shared = new();

    public ValueTask InitializeAsync() => new(_container.StartAsync(TestContext.Current.CancellationToken));

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>
    /// The marker's capability on this server: its runtime role with a password and its database, the role its owner -
    /// enough for a test to create the store's tables (the roles step's DDL role comes with Hosting, plan row 1.12).
    /// Each marker belongs to one test, so each database is made once per run.
    /// </summary>
    public async Task CreateCapabilityAsync<TStore>()
        where TStore : ICapabilityStore
    {
        var stem = TStore.Capability.Replace('-', '_');
        await using var admin = await OpenAdminAsync();
        await ExecuteAsync(admin, $"CREATE ROLE id_{stem} LOGIN PASSWORD '{Password}'");
        await ExecuteAsync(admin, $"CREATE DATABASE ubisum_{stem} OWNER id_{stem}");
    }

    /// <summary>
    /// The marker's capability made once per run with the tables <paramref name="tables"/> declares, for the tests of
    /// one class to share; they keep apart by their own IDs.
    /// </summary>
    public Task CreateSharedCapabilityAsync<TStore>(Action<StoreOptions> tables)
        where TStore : ICapabilityStore =>
        _shared.GetOrAdd(
                typeof(TStore),
                _ => new Lazy<Task>(async () =>
                {
                    await CreateCapabilityAsync<TStore>();
                    await CreateTablesAsync<TStore>(tables);
                }))
            .Value;

    /// <summary>
    /// The test's stand-in for the start's migration (plan row 1.12): the tables <paramref name="tables"/> declares
    /// and the Kernel's own (the processed table, Kernel spec 4.5), as the capability's store declares them, made as
    /// the database's owner.
    /// </summary>
    public async Task CreateTablesAsync<TStore>(Action<StoreOptions> tables)
        where TStore : ICapabilityStore
    {
        var database = DatabaseSettings.Read(TStore.Capability, Section());
        using var store = DocumentStore.For(options =>
        {
            options.Connection(DataSourcePlan.ConnectionString(database));
            ProcessedTable.DeclareIn(options);
            tables(options);
        });
        await store.Storage.ApplyAllConfiguredChangesToDatabaseAsync();
    }

    /// <summary>A capability's database section on this server, in the Password mode.</summary>
    public IConfigurationSection Section() =>
        Sections.Of(("Server", _container.Hostname), ("Port", Port), ("Authentication", "Password"), ("Password", Password));

    /// <summary>
    /// A capability's database section on this server in the EntraToken mode, by default: the token comes from the
    /// test's <see cref="IDatabaseCredentials"/>, which gives <see cref="Password"/>.
    /// </summary>
    public IConfigurationSection EntraSection(string clientId) =>
        Sections.Of(("Server", _container.Hostname), ("Port", Port), ("ClientId", clientId));

    private string Port =>
        _container.GetMappedPublicPort(PostgreSqlBuilder.PostgreSqlPort).ToString(
            System.Globalization.CultureInfo.InvariantCulture);

    private async Task<NpgsqlConnection> OpenAdminAsync()
    {
        var connection = new NpgsqlConnection(
            new NpgsqlConnectionStringBuilder(_container.GetConnectionString()) { Pooling = false }.ConnectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        return connection;
    }

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(TestContext.Current.CancellationToken);
    }
}
