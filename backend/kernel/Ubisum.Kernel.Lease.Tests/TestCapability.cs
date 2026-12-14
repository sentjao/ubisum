using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// A capability's database and its two roles, as the roles step makes them (Kernel spec 5.7) — the test's stand-in
/// for that step, which belongs to <c>Hosting</c>: the roles, the database owned by the DDL role, <c>CONNECT</c> for
/// the two roles only, then the Kernel's part — <see cref="GenerationHistorySchema"/> — under <c>SET ROLE</c> to the
/// DDL role.
/// </summary>
public sealed class TestCapability(PostgreSqlServer server, string name)
{
    private const string Password = "test";

    public string Database => name;

    public string RuntimeRole => $"id-{name}";

    public string DdlRole => $"id-{name}-ddl";

    public GenerationHistorySchema Schema => new(RuntimeRole);

    public Task<NpgsqlConnection> OpenAsRuntimeAsync() => server.OpenAsync(As(RuntimeRole, Password));

    public Task<NpgsqlConnection> OpenAsDdlAsync() => server.OpenAsync(As(DdlRole, Password));

    /// <summary>The administrator, in the capability's database.</summary>
    public Task<NpgsqlConnection> OpenAsAdminAsync() =>
        server.OpenAsync(new NpgsqlConnectionStringBuilder(server.AdminConnectionString) { Database = Database }.ConnectionString);

    /// <summary>The Kernel's part of the roles step, run again: as the DDL role, the way the roles step runs it.</summary>
    public async Task EnsureSchemaAsync()
    {
        await using var admin = await OpenAsAdminAsync();
        await Sql.ExecuteAsync(admin, $"SET ROLE {Quote(DdlRole)}");
        await Schema.EnsureAsync(admin, TestContext.Current.CancellationToken);
    }

    internal async Task SetUpAsync()
    {
        await using (var onServer = await server.OpenAsync(server.AdminConnectionString))
        {
            await Sql.ExecuteAsync(onServer, $"CREATE ROLE {Quote(RuntimeRole)} LOGIN PASSWORD '{Password}'");
            await Sql.ExecuteAsync(onServer, $"CREATE ROLE {Quote(DdlRole)} LOGIN PASSWORD '{Password}'");
            await Sql.ExecuteAsync(onServer, $"CREATE DATABASE {Quote(Database)} OWNER {Quote(DdlRole)}");
            await Sql.ExecuteAsync(onServer, $"REVOKE CONNECT ON DATABASE {Quote(Database)} FROM PUBLIC");
            await Sql.ExecuteAsync(onServer, $"GRANT CONNECT ON DATABASE {Quote(Database)} TO {Quote(RuntimeRole)}, {Quote(DdlRole)}");
        }

        await EnsureSchemaAsync();
    }

    private string As(string role, string password) =>
        new NpgsqlConnectionStringBuilder(server.AdminConnectionString)
        {
            Database = Database,
            Username = role,
            Password = password,
        }.ConnectionString;

    private static string Quote(string identifier) => PgQuote.Identifier(identifier);
}
