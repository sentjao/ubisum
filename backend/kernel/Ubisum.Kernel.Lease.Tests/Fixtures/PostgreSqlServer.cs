using Npgsql;
using Testcontainers.PostgreSql;

[assembly: AssemblyFixture(typeof(Ubisum.Kernel.Lease.Tests.PostgreSqlServer))]

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// One PostgreSQL 18 for the whole run (Testcontainers), shared by every test; each test makes its own capability
/// (<see cref="CreateCapabilityAsync"/>) — its own database and roles — so the tests are apart and may run at once.
/// </summary>
public sealed class PostgreSqlServer : IAsyncLifetime
{
    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    /// <summary>The administrator (<c>postgres</c>) on the server's <c>postgres</c> database.</summary>
    public string AdminConnectionString => _container.GetConnectionString();

    public ValueTask InitializeAsync() => new(_container.StartAsync(TestContext.Current.CancellationToken));

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>A new capability on this server, set up as the roles step sets one up (Kernel spec 5.7).</summary>
    public async Task<TestCapability> CreateCapabilityAsync()
    {
        var capability = new TestCapability(this, $"cap-{Guid.NewGuid():N}"[..20]);   // a hyphen, as in a capability's name
        await capability.SetUpAsync();
        return capability;
    }

    public async Task<NpgsqlConnection> OpenAsync(string connectionString)
    {
        var connection = new NpgsqlConnection(
            new NpgsqlConnectionStringBuilder(connectionString) { Pooling = false }.ConnectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        return connection;
    }
}
