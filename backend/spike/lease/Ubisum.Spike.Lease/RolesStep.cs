using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>The roles step found the frozen function changed: its text in code is not the one in the database.</summary>
public sealed class FrozenFunctionChangedException(string message) : Exception(message);

/// <summary>
/// The spike's roles step (Kernel spec 5.7): the Kernel's infrastructure in the capability's database - the
/// generation history (4.11, "The generation", item 3) and the reaper's function (4.11, "The reaper", item 6).
/// In production the deploy workflow runs it in every deployment, under SET ROLE to the DDL role; in the spike
/// it runs as postgres, before any replica. Idempotent: run again, it changes nothing. The comparison of the
/// function is pure and lives with it (<see cref="Reaper.FindDifference"/>); this class is the I/O.
/// </summary>
/// <param name="admin">An open connection of the role that creates the objects.</param>
public sealed class RolesStep(NpgsqlConnection admin)
{
    /// <summary>
    /// Creates what is absent; checks what is present. <paramref name="runtimeRole"/> - the role the replicas run
    /// under, granted EXECUTE on the reaper's function; null in the spike's runs, where every replica is postgres.
    /// </summary>
    public async Task RunAsync(string? runtimeRole, CancellationToken cancellationToken)
    {
        await ExecuteAsync(EmbeddedSql.Read("generations.sql"), cancellationToken);
        await EnsureReaperAsync(runtimeRole, cancellationToken);
    }

    // Created only if absent - never CREATE OR REPLACE, which would change a frozen version under the old
    // replicas silently; if present, its header and its whole body must be exactly ours.
    private async Task EnsureReaperAsync(string? runtimeRole, CancellationToken cancellationToken)
    {
        var present = await ReadReaperAsync(cancellationToken);
        if (present is null)
        {
            await CreateReaperAsync(runtimeRole, cancellationToken);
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

    private async Task CreateReaperAsync(string? runtimeRole, CancellationToken cancellationToken)
    {
        await ExecuteAsync(Reaper.Text, cancellationToken);

        // PostgreSQL grants EXECUTE on every new function to PUBLIC: without this, another capability's runtime
        // role could call it (5.7).
        await ExecuteAsync($"REVOKE EXECUTE ON FUNCTION {Reaper.Function}(interval, text) FROM PUBLIC", cancellationToken);
        if (runtimeRole is not null)
        {
            await ExecuteAsync(
                $"GRANT EXECUTE ON FUNCTION {Reaper.Function}(interval, text) TO {QuoteIdentifier(runtimeRole)}",
                cancellationToken);
        }
    }

    private async Task<CatalogFunction?> ReadReaperAsync(CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            $"""
            SELECT pg_get_function_identity_arguments(p.oid), pg_get_function_result(p.oid), l.lanname, p.prosecdef, p.prosrc
            FROM pg_proc p
            JOIN pg_language l ON l.oid = p.prolang
            WHERE p.oid = to_regprocedure('{Reaper.Function}(interval, text)')
            """,
            admin);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        return await reader.ReadAsync(cancellationToken)
            ? new CatalogFunction(reader.GetString(0), reader.GetString(1), reader.GetString(2), reader.GetBoolean(3), reader.GetString(4))
            : null;
    }

    private async Task ExecuteAsync(string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, admin);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }

    private static string QuoteIdentifier(string name) => "\"" + name.Replace("\"", "\"\"", StringComparison.Ordinal) + "\"";
}
