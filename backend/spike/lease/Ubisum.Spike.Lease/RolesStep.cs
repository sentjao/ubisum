using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>The roles step found the frozen function changed: its text in code is not the one in the database.</summary>
public sealed class FrozenFunctionChangedException(string message) : Exception(message);

/// <summary>
/// The spike's roles step (Kernel spec 5.7) in its local and CI form (item 5): the capability's two password roles, its
/// database owned by the DDL role with <c>CONNECT</c> revoked from <c>PUBLIC</c>, the roles' settings, and - under
/// <c>SET ROLE</c> to the DDL role, so that it owns them - the Kernel's infrastructure in that database: the schema
/// <c>kernel</c>, the generation history (4.11, "The generation", item 3) and the reaper's function (4.11, "The reaper",
/// item 6), with explicit grants to the runtime role. Run by an administrator (in the spike <c>postgres</c>; in Azure the
/// deploy workflow's Entra administrator), never by the running application. Idempotent: run again, it changes nothing.
/// The function's comparison is pure and lives with it (<see cref="Reaper.FindDifference"/>); this class is the I/O.
/// </summary>
/// <param name="server">The administrator's connection string to the server's <c>postgres</c> database.</param>
/// <param name="capability">The capability's database and roles.</param>
public sealed class RolesStep(string server, CapabilityRoles capability)
{
    public async Task RunAsync(CancellationToken cancellationToken)
    {
        await using (var onServer = await OpenAsync(server, cancellationToken))
        {
            await EnsureRoleAsync(onServer, capability.RuntimeRole, cancellationToken);
            await EnsureRoleAsync(onServer, capability.DdlRole, cancellationToken);
            await EnsureDatabaseOwnedByTheDdlRoleAsync(onServer, cancellationToken);
            await GrantConnectToTheTwoRolesOnlyAsync(onServer, cancellationToken);
            await SetTheRolesSettingsAsync(onServer, cancellationToken);
        }

        await using var inDatabase = await OpenAsync(capability.AdminConnectionString(server), cancellationToken);
        await ExecuteAsync(inDatabase, $"SET ROLE {Ddl}", cancellationToken);
        await ExecuteAsync(inDatabase, EmbeddedSql.Read("generations.sql"), cancellationToken);
        await ExecuteAsync(inDatabase, $"GRANT USAGE ON SCHEMA kernel TO {Runtime}", cancellationToken);
        await ExecuteAsync(inDatabase, $"GRANT SELECT, INSERT, UPDATE ON kernel.kernel_generations TO {Runtime}", cancellationToken);
        await EnsureReaperAsync(inDatabase, cancellationToken);
        await ExecuteAsync(inDatabase, "RESET ROLE", cancellationToken);
    }

    private string Runtime => PgQuote.Identifier(capability.RuntimeRole);

    private string Ddl => PgQuote.Identifier(capability.DdlRole);

    private string Database => PgQuote.Identifier(capability.Database);

    // In Azure: pgaadauth_create_principal for the identity (5.7, item 2); locally a password role.
    private async Task EnsureRoleAsync(NpgsqlConnection onServer, string role, CancellationToken cancellationToken)
    {
        if (!await ExistsAsync(onServer, "SELECT 1 FROM pg_roles WHERE rolname = @name", role, cancellationToken))
        {
            await ExecuteAsync(
                onServer,
                $"CREATE ROLE {PgQuote.Identifier(role)} LOGIN PASSWORD {PgQuote.Literal(CapabilityRoles.LocalPassword)}",
                cancellationToken);
        }
    }

    // In Azure Bicep creates the database; locally the step does, if it is absent. Either way the DDL role owns it
    // (Marten's and Wolverine's migrations need it).
    private async Task EnsureDatabaseOwnedByTheDdlRoleAsync(NpgsqlConnection onServer, CancellationToken cancellationToken)
    {
        var present = await ExistsAsync(onServer, "SELECT 1 FROM pg_database WHERE datname = @name", capability.Database, cancellationToken);
        await ExecuteAsync(
            onServer,
            present ? $"ALTER DATABASE {Database} OWNER TO {Ddl}" : $"CREATE DATABASE {Database} OWNER {Ddl}",
            cancellationToken);
    }

    // PostgreSQL grants CONNECT on every database to PUBLIC by default: without the REVOKE, another capability's
    // role could connect to this one's database (5.7, item 2).
    private async Task GrantConnectToTheTwoRolesOnlyAsync(NpgsqlConnection onServer, CancellationToken cancellationToken)
    {
        await ExecuteAsync(onServer, $"REVOKE CONNECT ON DATABASE {Database} FROM PUBLIC", cancellationToken);
        await ExecuteAsync(onServer, $"GRANT CONNECT ON DATABASE {Database} TO {Runtime}, {Ddl}", cancellationToken);
    }

    private async Task SetTheRolesSettingsAsync(NpgsqlConnection onServer, CancellationToken cancellationToken)
    {
        foreach (var (name, value) in CapabilityRoles.RuntimeSettings)
        {
            await ExecuteAsync(onServer, $"ALTER ROLE {Runtime} IN DATABASE {Database} SET {name} = {PgQuote.Literal(value)}", cancellationToken);
        }

        foreach (var (name, value) in CapabilityRoles.DdlSettings)
        {
            await ExecuteAsync(onServer, $"ALTER ROLE {Ddl} IN DATABASE {Database} SET {name} = {PgQuote.Literal(value)}", cancellationToken);
        }
    }

    // Created only if absent - never CREATE OR REPLACE, which would change a frozen version under the old
    // replicas silently; if present, its header and its whole body must be exactly ours.
    private async Task EnsureReaperAsync(NpgsqlConnection inDatabase, CancellationToken cancellationToken)
    {
        var present = await ReadReaperAsync(inDatabase, cancellationToken);
        if (present is null)
        {
            await CreateReaperAsync(inDatabase, cancellationToken);
            return;
        }

        var problem = Reaper.FindDifference(present, Reaper.BodyOf(Reaper.Text));
        if (problem is not null)
        {
            throw new FrozenFunctionChangedException(
                $"{Reaper.Function}: {problem} - the frozen function was changed in code; restore its text, or create " +
                $"{Reaper.Function}_v2 beside it (Kernel spec 4.11, the reaper, item 6)");
        }
    }

    // PostgreSQL grants EXECUTE on every new function to PUBLIC: without the REVOKE, another capability's runtime role
    // could call it (5.7); then EXECUTE to this capability's runtime role only.
    private async Task CreateReaperAsync(NpgsqlConnection inDatabase, CancellationToken cancellationToken)
    {
        await ExecuteAsync(inDatabase, Reaper.Text, cancellationToken);
        await ExecuteAsync(inDatabase, $"REVOKE EXECUTE ON FUNCTION {Reaper.Function}(interval, text) FROM PUBLIC", cancellationToken);
        await ExecuteAsync(inDatabase, $"GRANT EXECUTE ON FUNCTION {Reaper.Function}(interval, text) TO {Runtime}", cancellationToken);
    }

    private async Task<CatalogFunction?> ReadReaperAsync(NpgsqlConnection inDatabase, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            $"""
            SELECT pg_get_function_identity_arguments(p.oid), pg_get_function_result(p.oid), l.lanname, p.prosecdef, p.prosrc
            FROM pg_proc p
            JOIN pg_language l ON l.oid = p.prolang
            WHERE p.oid = to_regprocedure('{Reaper.Function}(interval, text)')
            """,
            inDatabase);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        return await reader.ReadAsync(cancellationToken)
            ? new CatalogFunction(reader.GetString(0), reader.GetString(1), reader.GetString(2), reader.GetBoolean(3), reader.GetString(4))
            : null;
    }

    private async Task<NpgsqlConnection> OpenAsync(string connectionString, CancellationToken cancellationToken)
    {
        var connection = new NpgsqlConnection(new NpgsqlConnectionStringBuilder(connectionString) { Pooling = false }.ConnectionString);
        await connection.OpenAsync(cancellationToken);
        return connection;
    }

    private async Task<bool> ExistsAsync(NpgsqlConnection connection, string sql, string name, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        command.Parameters.AddWithValue("name", name);
        return await command.ExecuteScalarAsync(cancellationToken) is not null;
    }

    private async Task ExecuteAsync(NpgsqlConnection connection, string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }
}
