using Marten;
using Npgsql;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// A capability's database and its two roles, as the roles step makes them (Kernel spec 5.7) — the test's stand-in for
/// that step: the roles, the database owned by the DDL role, <c>CONNECT</c> for the two roles only, then the Kernel's
/// part (the generation history, the reaper) under <c>SET ROLE</c> to the DDL role. What a test looks at, it reads as
/// the administrator. Made by <see cref="PostgreSqlServer.CreateCapabilityAsync"/> only, so one a test holds is set up.
/// </summary>
public sealed class TestDatabase
{
    private readonly PostgreSqlServer _server;

    internal TestDatabase(PostgreSqlServer server, string capability)
    {
        _server = server;
        Capability = capability;
        RuntimeRole = PgRole.Create(capability, RoleType.RuntimeRole);
        DdlRole = PgRole.Create(capability, RoleType.DdlRole);
    }

    public string Capability { get; }

    /// <summary><c>ubisum_&lt;capability&gt;</c>, its <c>-</c> written <c>_</c> (5.7).</summary>
    public string Name => $"ubisum_{Capability.Replace('-', '_')}";

    public PgRole RuntimeRole { get; }

    public PgRole DdlRole { get; }

    /// <summary>The generation's state, or null when its stamp has no row.</summary>
    public async Task<string?> StateOfAsync(GenerationStamp stamp)
    {
        var states = await ColumnAsync($"SELECT state FROM kernel.kernel_generations WHERE stamp = '{stamp}'");
        return states.SingleOrDefault();
    }

    /// <summary>Every generation's stamp, in order.</summary>
    public Task<List<string>> StampsAsync() =>
        ColumnAsync("SELECT stamp FROM kernel.kernel_generations ORDER BY stamp");

    /// <summary>A generation recorded as a newer deployment would have left it.</summary>
    public Task RecordAsync(GenerationStamp stamp, string state) =>
        ExecuteAsync(
            "INSERT INTO kernel.kernel_generations (stamp, revision, app_version, state) " +
            $"VALUES ('{stamp}', 'core--other', '9.9.9', '{state}')");

    /// <summary>The application names of the sessions open on the database: each lease's identity.</summary>
    public Task<List<string>> SessionsAsync() =>
        ColumnAsync(
            "SELECT application_name FROM pg_catalog.pg_stat_activity " +
            $"WHERE datname = '{Name}' AND pid <> pg_catalog.pg_backend_pid() ORDER BY application_name");

    /// <summary>
    /// Until no session is open on the database: a closed connection's backend ends a moment later, as the server sees
    /// it. Fails after 5 s.
    /// </summary>
    public async Task WaitUntilNoSessionAsync()
    {
        for (var attempt = 0; attempt < 50 && (await SessionsAsync()).Count > 0; attempt++)
        {
            await Task.Delay(100, TestContext.Current.CancellationToken);
        }

        Assert.Empty(await SessionsAsync());
    }

    /// <summary>The advisory locks held in the database, each as its mode.</summary>
    public Task<List<string>> AdvisoryLocksAsync() =>
        ColumnAsync(
            "SELECT l.mode FROM pg_catalog.pg_locks AS l JOIN pg_catalog.pg_database AS d ON d.oid = l.database " +
            $"WHERE l.locktype = 'advisory' AND d.datname = '{Name}' ORDER BY l.mode");

    /// <summary>Ends every session on the database from outside, as a failover does: the lease is lost.</summary>
    public Task TerminateSessionsAsync() =>
        ExecuteAsync(
            "SELECT pg_catalog.pg_terminate_backend(pid) FROM pg_catalog.pg_stat_activity " +
            $"WHERE datname = '{Name}' AND pid <> pg_catalog.pg_backend_pid()");

    internal async Task SetUpAsync()
    {
        await using (var onServer = await _server.OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(onServer, $"CREATE ROLE {RuntimeRole} LOGIN PASSWORD '{PostgreSqlServer.Password}'");
            await Sql.ExecuteAsync(onServer, $"CREATE ROLE {DdlRole} LOGIN PASSWORD '{PostgreSqlServer.Password}'");
            await Sql.ExecuteAsync(onServer, $"ALTER ROLE {DdlRole} SET lock_timeout = '5s'");   // the roles step's (5.10)
            await Sql.ExecuteAsync(onServer, $"CREATE DATABASE {Name} OWNER {DdlRole}");
            await Sql.ExecuteAsync(onServer, $"REVOKE CONNECT ON DATABASE {Name} FROM PUBLIC");
            await Sql.ExecuteAsync(onServer, $"GRANT CONNECT ON DATABASE {Name} TO {RuntimeRole}, {DdlRole}");
        }

        await using var admin = await _server.OpenAsAdminAsync(Name);
        await Sql.ExecuteAsync(admin, $"SET ROLE {DdlRole}");
        await new GenerationHistorySchema(RuntimeRole).EnsureAsync(admin, TestContext.Current.CancellationToken);
        await new ReaperFunction(RuntimeRole).EnsureAsync(admin, TestContext.Current.CancellationToken);
    }

    /// <summary>
    /// The store's tables, for a test without a host - its stand-in for the start's migration (Kernel spec 11.1): made by
    /// the DDL role, the runtime role given only their data by the default privileges. Once, on a database without them.
    /// </summary>
    public async Task CreateTablesAsync(IDocumentStore store)
    {
        await ExecuteAsDdlRoleAsync(
            $"""
             ALTER DEFAULT PRIVILEGES GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO {RuntimeRole};
             ALTER DEFAULT PRIVILEGES GRANT USAGE, SELECT ON SEQUENCES TO {RuntimeRole};
             """);
        await ExecuteAsDdlRoleAsync(store.Storage.ToDatabaseScript());
    }

    /// <summary>Statements run as the DDL role, as an earlier release's migration would have run them.</summary>
    public async Task ExecuteAsDdlRoleAsync(string sql)
    {
        await using var admin = await _server.OpenAsAdminAsync(Name);
        await Sql.ExecuteAsync(admin, $"SET ROLE {DdlRole}");
        await Sql.ExecuteAsync(admin, sql);
    }

    /// <summary>The capability's runtime role on its database, as Marten's data source signs in.</summary>
    public async Task<NpgsqlConnection> OpenAsRuntimeRoleAsync()
    {
        await using var admin = await _server.OpenAsAdminAsync(Name);
        var settings = new NpgsqlConnectionStringBuilder(admin.ConnectionString)
        {
            Username = RuntimeRole.Name,
            Password = PostgreSqlServer.Password,
        };
        var connection = new NpgsqlConnection(settings.ConnectionString);
        await connection.OpenAsync(TestContext.Current.CancellationToken);
        return connection;
    }

    /// <summary>The administrator on the database: a test's own session, as another start's would be.</summary>
    public Task<NpgsqlConnection> OpenAsAdminAsync() =>
        _server.OpenAsAdminAsync(Name);

    /// <summary>One column of rows as text, read as the administrator.</summary>
    public async Task<List<string>> ColumnAsync(string sql)
    {
        await using var admin = await _server.OpenAsAdminAsync(Name);
        return await Sql.ColumnAsync(admin, sql);
    }

    private async Task ExecuteAsync(string sql)
    {
        await using var admin = await _server.OpenAsAdminAsync(Name);
        await Sql.ExecuteAsync(admin, sql);
    }
}
