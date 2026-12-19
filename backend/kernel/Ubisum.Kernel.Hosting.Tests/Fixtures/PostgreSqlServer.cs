using Npgsql;
using Testcontainers.PostgreSql;

[assembly: AssemblyFixture(typeof(Ubisum.Kernel.Hosting.Tests.PostgreSqlServer))]

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// One PostgreSQL 18 for the whole run (Testcontainers), shared by every integration test; each test makes its own
/// capability's database (<see cref="CreateCapabilityAsync"/>), so the tests are apart and may run at once. Copied from
/// the lease's tests, as Storage's tests did; the shared <c>Ubisum.Kernel.Testing</c> comes with plan row 1.16.
/// </summary>
public sealed class PostgreSqlServer : IAsyncLifetime
{
    /// <summary>The runtime role's password; in the EntraToken mode, the token the test's credential gives.</summary>
    public const string Password = "hosting-test";

    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    public string Host => _container.Hostname;

    public int Port => _container.GetMappedPublicPort(PostgreSqlBuilder.PostgreSqlPort);

    public ValueTask InitializeAsync() => new(_container.StartAsync(TestContext.Current.CancellationToken));

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>The capability's database, set up as the roles step sets one up (Kernel spec 5.7).</summary>
    public async Task<TestDatabase> CreateCapabilityAsync(string capability)
    {
        var database = new TestDatabase(this, capability);
        await database.SetUpAsync();
        return database;
    }

    /// <summary>The administrator (<c>postgres</c>), on <paramref name="database"/> or on the server's own.</summary>
    public async Task<NpgsqlConnection> OpenAsAdminAsync(string? database = null)
    {
        var settings = new NpgsqlConnectionStringBuilder(_container.GetConnectionString()) { Pooling = false };
        if (database is not null)
        {
            settings.Database = database;
        }

        var connection = new NpgsqlConnection(settings.ConnectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        return connection;
    }
}
