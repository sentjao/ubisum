using Npgsql;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The roles step on a real PostgreSQL 18 (Kernel spec 5.7, items 2 and 5): two roles per capability, the DDL role the
/// owner, <c>CONNECT</c> for the two roles only, each role's settings in its database, the runtime role with data
/// access only - "a DDL statement from the runtime role fails in the integration tests, not first in Azure".
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class RolesStepTests(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly CapabilityRoles Capability = SpikeDatabase.Capability;

    [Fact]
    public async Task TheDdlRoleOwnsTheDatabaseAndEveryObjectOfTheKernel()
    {
        await using var admin = await database.OpenAsync();

        Assert.Equal(
            [Capability.DdlRole, Capability.DdlRole, Capability.DdlRole, Capability.DdlRole],
            await ScalarsAsync(
                admin,
                $"""
                SELECT pg_get_userbyid(datdba) FROM pg_database WHERE datname = '{Capability.Database}'
                UNION ALL SELECT pg_get_userbyid(nspowner) FROM pg_namespace WHERE nspname = 'kernel'
                UNION ALL SELECT tableowner FROM pg_tables WHERE schemaname = 'kernel' AND tablename = 'kernel_generations'
                UNION ALL SELECT pg_get_userbyid(proowner) FROM pg_proc WHERE oid = to_regprocedure('{Reaper.Function}(interval, text)')
                """));
    }

    [Fact]
    public async Task AReplicaRunsAsTheRuntimeRoleInTheCapabilitysDatabase()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        var a1 = scene.Start("A1", Generation.A);
        await a1.ReportsAsync(ReplicaEventKind.GateOpened);

        await using var admin = await database.OpenAsync();
        Assert.Equal(
            [$"{Capability.RuntimeRole} {Capability.Database}"],
            await ScalarsAsync(
                admin,
                "SELECT usename || ' ' || datname FROM pg_stat_activity WHERE split_part(application_name, ':', 3) = 'A1'"));
    }

    [Fact]
    public async Task TheRuntimeRoleReadsAndWritesTheHistoryButChangesNoSchema()
    {
        await using var runtime = await OpenAsAsync(Capability.RuntimeRole);
        await ScalarsAsync(runtime, "SELECT count(*)::text FROM kernel.kernel_generations");

        foreach (var ddl in new[]
                 {
                     "CREATE TABLE kernel.intruder (x int)",
                     "CREATE TABLE public.intruder (x int)",
                     "ALTER TABLE kernel.kernel_generations ADD COLUMN intruder int",
                     "DROP TABLE kernel.kernel_generations",
                     "CREATE SCHEMA intruder",
                 })
        {
            var refused = await Assert.ThrowsAsync<PostgresException>(() => ExecuteAsync(runtime, ddl));
            Assert.True(
                refused.SqlState is PostgresErrorCodes.InsufficientPrivilege,
                $"{ddl}: {refused.SqlState} {refused.MessageText}");
        }
    }

    [Fact]
    public async Task ARoleThatIsNotTheCapabilitysCannotConnectToItsDatabase()
    {
        await database.ExecuteAsync(
            """
            DO $$
            BEGIN
                IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'id-evidence') THEN
                    CREATE ROLE "id-evidence" LOGIN PASSWORD 'spike';
                END IF;
            END
            $$;
            """);

        var refused = await Assert.ThrowsAsync<PostgresException>(() => OpenAsAsync("id-evidence"));

        Assert.Equal(PostgresErrorCodes.InsufficientPrivilege, refused.SqlState);
        Assert.Contains($"permission denied for database \"{Capability.Database}\"", refused.MessageText, StringComparison.Ordinal);
    }

    [Fact]
    public async Task EachRoleHasItsSettingsInItsDatabaseAtEveryConnection()
    {
        await using var runtime = await OpenAsAsync(Capability.RuntimeRole);
        await using var ddl = await OpenAsAsync(Capability.DdlRole);

        Assert.Equal(["30s", "30s", "30s"], await ShowAsync(runtime, "statement_timeout", "transaction_timeout", "idle_in_transaction_session_timeout"));
        Assert.Equal(["10min", "0", "5s"], await ShowAsync(ddl, "statement_timeout", "transaction_timeout", "lock_timeout"));
    }

    [Fact]
    public async Task TheRolesStepRunAgainChangesNothing()
    {
        var before = await GrantsAsync();

        await database.RolesStep().RunAsync(CancellationToken.None);

        Assert.Equal(before, await GrantsAsync());
    }

    // What the step grants: the database's ACL, the schema's, the table's, the function's.
    private async Task<string[]> GrantsAsync()
    {
        await using var admin = await database.OpenAsync();
        return await ScalarsAsync(
            admin,
            $"""
            SELECT coalesce(datacl::text, '') FROM pg_database WHERE datname = '{Capability.Database}'
            UNION ALL SELECT coalesce(nspacl::text, '') FROM pg_namespace WHERE nspname = 'kernel'
            UNION ALL SELECT coalesce(relacl::text, '') FROM pg_class WHERE oid = 'kernel.kernel_generations'::regclass
            UNION ALL SELECT coalesce(proacl::text, '') FROM pg_proc WHERE oid = to_regprocedure('{Reaper.Function}(interval, text)')
            """);
    }

    private async Task<NpgsqlConnection> OpenAsAsync(string role)
    {
        var connection = new NpgsqlConnection(
            new NpgsqlConnectionStringBuilder(database.AdminConnectionString)
            {
                Username = role, Password = CapabilityRoles.LocalPassword, Pooling = false,
            }.ConnectionString);
        try
        {
            await connection.OpenAsync(CancellationToken.None);
            return connection;
        }
        catch
        {
            await connection.DisposeAsync();
            throw;
        }
    }

    private static async Task<string[]> ShowAsync(NpgsqlConnection connection, params string[] settings)
    {
        var values = new List<string>();
        foreach (var setting in settings)
        {
            values.AddRange(await ScalarsAsync(connection, $"SHOW {setting}"));
        }

        return [.. values];
    }

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(CancellationToken.None);
    }

    private static async Task<string[]> ScalarsAsync(NpgsqlConnection connection, string sql)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var values = new List<string>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            values.Add(reader.GetString(0));
        }

        return [.. values];
    }
}
