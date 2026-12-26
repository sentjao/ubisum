using Npgsql;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// A capability's database (<see cref="TestDatabase"/>) as the lease's tests open it: sessions that carry a process's
/// identity, a session of the DDL role or of a stranger, and the Kernel's part of the roles step run once more.
/// </summary>
public sealed class TestCapability(PostgreSqlServer server, TestDatabase database)
{
    public PgRole RuntimeRole => database.RuntimeRole;

    public PgRole DdlRole => database.DdlRole;

    /// <summary>The capability's database under its runtime role, as the configuration gives it.</summary>
    public string RuntimeConnectionString => As(RuntimeRole.Name);

    /// <summary>The administrator, in the capability's database.</summary>
    public Task<NpgsqlConnection> OpenAsAdminAsync() =>
        database.OpenAsAdminAsync();

    public Task<NpgsqlConnection> OpenAsRuntimeAsync() =>
        database.OpenAsRuntimeRoleAsync();

    /// <summary>A session of a process: the runtime role, the process's identity as its Application Name (4.11).</summary>
    public Task<NpgsqlConnection> OpenAsProcessAsync(string applicationName) =>
        OpenAsync(As(RuntimeRole.Name, applicationName));

    public Task<NpgsqlConnection> OpenAsDdlAsync(string applicationName) =>
        OpenAsync(As(DdlRole.Name, applicationName));

    /// <summary>Another role that may connect to this database and use the schema, but is not the capability's.</summary>
    public async Task<NpgsqlConnection> OpenAsStrangerAsync()
    {
        var stranger = $"{RuntimeRole}_stranger";
        await using (var admin = await OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"CREATE ROLE {stranger} LOGIN PASSWORD '{PostgreSqlServer.Password}'");
            await Sql.ExecuteAsync(admin, $"GRANT CONNECT ON DATABASE {database.Name} TO {stranger}");
            await Sql.ExecuteAsync(admin, $"GRANT USAGE ON SCHEMA kernel TO {stranger}");
        }

        return await OpenAsync(As(stranger));
    }

    /// <summary>The Kernel's part of the roles step, run again: as the DDL role, the way the roles step runs it.</summary>
    public async Task EnsureSchemaAsync()
    {
        await using var admin = await OpenAsAdminAsync();
        await Sql.ExecuteAsync(admin, $"SET ROLE {DdlRole}");
        await new GenerationHistorySchema(RuntimeRole).EnsureAsync(admin, TestContext.Current.CancellationToken);
        await new ReaperFunction(RuntimeRole).EnsureAsync(admin, TestContext.Current.CancellationToken);
    }

    private static async Task<NpgsqlConnection> OpenAsync(string connectionString)
    {
        var connection = new NpgsqlConnection(connectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        return connection;
    }

    private string As(string role, string? applicationName = null) =>
        new NpgsqlConnectionStringBuilder
        {
            Host = server.Host,
            Port = server.Port,
            Database = database.Name,
            Username = role,
            Password = PostgreSqlServer.Password,
            ApplicationName = applicationName,
            Pooling = false,
        }.ConnectionString;
}
