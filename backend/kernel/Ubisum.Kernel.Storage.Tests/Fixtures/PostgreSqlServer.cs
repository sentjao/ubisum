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

    public ValueTask InitializeAsync() => new(_container.StartAsync(TestContext.Current.CancellationToken));

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>
    /// A new capability: its runtime role with a password and its database, the role its owner — enough for a test to
    /// create the store's tables (the roles step's DDL role comes with Hosting, plan row 1.12).
    /// </summary>
    public async Task<string> CreateCapabilityAsync()
    {
        var capability = $"cap-{Guid.NewGuid():N}"[..20];   // a hyphen, as in a capability's name
        var stem = capability.Replace('-', '_');
        await using var admin = await OpenAdminAsync();
        await ExecuteAsync(admin, $"CREATE ROLE id_{stem} LOGIN PASSWORD '{Password}'");
        await ExecuteAsync(admin, $"CREATE DATABASE ubisum_{stem} OWNER id_{stem}");
        return capability;
    }

    /// <summary>The capability's database section on this server, in the Password mode.</summary>
    public IConfigurationSection SectionFor(string capability)
    {
        var port = _container.GetMappedPublicPort(PostgreSqlBuilder.PostgreSqlPort).ToString(
            System.Globalization.CultureInfo.InvariantCulture);
        return Sections.Of(
            ("Server", _container.Hostname),
            ("PooledPort", port),
            ("DirectPort", port),
            ("Authentication", "Password"),
            ("Password", Password));
    }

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
