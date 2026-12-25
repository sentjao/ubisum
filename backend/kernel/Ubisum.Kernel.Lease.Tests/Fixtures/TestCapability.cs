using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// A capability's database and its two roles, as the roles step makes them (Kernel spec 5.7) — the test's stand-in
/// for that step, which belongs to <c>Hosting</c>: the roles, the database owned by the DDL role, <c>CONNECT</c> for
/// the two roles only, then the Kernel's part — <see cref="GenerationHistorySchema"/>, <see cref="ReaperFunction"/> —
/// under <c>SET ROLE</c> to the DDL role.
/// </summary>
public sealed class TestCapability(PostgreSqlServer server, string name)
{
    private const string _password = "test";

    /// <summary><c>ubisum_&lt;capability&gt;</c>, its <c>-</c> written <c>_</c> (5.7); its own type comes with the roles step.</summary>
    public string Database => $"ubisum_{name.Replace('-', '_')}";

    public PgRole RuntimeRole { get; } = PgRole.Create(name, RoleType.RuntimeRole);

    public PgRole DdlRole { get; } = PgRole.Create(name, RoleType.DdlRole);

    public GenerationHistorySchema Schema => new(RuntimeRole);

    public ReaperFunction Reaper => new(RuntimeRole);

    /// <summary>The capability's database under its runtime role, as the configuration gives it.</summary>
    public string RuntimeConnectionString => As(RuntimeRole, _password);

    public Task<NpgsqlConnection> OpenAsRuntimeAsync() => server.OpenAsync(As(RuntimeRole, _password));

    /// <summary>A session of a process: the runtime role, the process's identity as its Application Name (4.11).</summary>
    public Task<NpgsqlConnection> OpenAsProcessAsync(string applicationName) =>
        server.OpenAsync(new NpgsqlConnectionStringBuilder(As(RuntimeRole, _password)) { ApplicationName = applicationName }.ConnectionString);

    /// <summary>Another role that may connect to this database and use the schema, but is not the capability's.</summary>
    public async Task<NpgsqlConnection> OpenAsStrangerAsync()
    {
        var stranger = $"{RuntimeRole}_stranger";
        await using (var admin = await OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"CREATE ROLE {stranger} LOGIN PASSWORD '{_password}'");
            await Sql.ExecuteAsync(admin, $"GRANT CONNECT ON DATABASE {Database} TO {stranger}");
            await Sql.ExecuteAsync(admin, $"GRANT USAGE ON SCHEMA kernel TO {stranger}");
        }

        return await server.OpenAsync(new NpgsqlConnectionStringBuilder(As(RuntimeRole, _password)) { Username = stranger }.ConnectionString);
    }

    public Task<NpgsqlConnection> OpenAsDdlAsync(string? applicationName = null) =>
        server.OpenAsync(new NpgsqlConnectionStringBuilder(As(DdlRole, _password)) { ApplicationName = applicationName }.ConnectionString);

    /// <summary>The administrator, in the capability's database.</summary>
    public Task<NpgsqlConnection> OpenAsAdminAsync() =>
        server.OpenAsync(new NpgsqlConnectionStringBuilder(server.AdminConnectionString) { Database = Database }.ConnectionString);

    /// <summary>The Kernel's part of the roles step, run again: as the DDL role, the way the roles step runs it.</summary>
    public async Task EnsureSchemaAsync()
    {
        await using var admin = await OpenAsAdminAsync();
        await Sql.ExecuteAsync(admin, $"SET ROLE {DdlRole}");
        await Schema.EnsureAsync(admin, TestContext.Current.CancellationToken);
        await Reaper.EnsureAsync(admin, TestContext.Current.CancellationToken);
    }

    internal async Task SetUpAsync()
    {
        await using (var onServer = await server.OpenAsync(server.AdminConnectionString))
        {
            await Sql.ExecuteAsync(onServer, $"CREATE ROLE {RuntimeRole} LOGIN PASSWORD '{_password}'");
            await Sql.ExecuteAsync(onServer, $"CREATE ROLE {DdlRole} LOGIN PASSWORD '{_password}'");
            await Sql.ExecuteAsync(onServer, $"CREATE DATABASE {Database} OWNER {DdlRole}");
            await Sql.ExecuteAsync(onServer, $"REVOKE CONNECT ON DATABASE {Database} FROM PUBLIC");
            await Sql.ExecuteAsync(onServer, $"GRANT CONNECT ON DATABASE {Database} TO {RuntimeRole}, {DdlRole}");
        }

        await EnsureSchemaAsync();
    }

    private string As(PgRole role, string password) =>
        new NpgsqlConnectionStringBuilder(server.AdminConnectionString)
        {
            Database = Database,
            Username = role.Name,
            Password = password,
        }.ConnectionString;
}
