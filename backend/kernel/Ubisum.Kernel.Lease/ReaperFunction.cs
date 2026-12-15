using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>The roles step found the frozen function changed: its text in code is not the one in the database.</summary>
public sealed class FrozenFunctionChangedException(string message) : Exception(message);

/// <summary>
/// The Kernel's part of the roles step for the reaper (Kernel spec 4.11, "The reaper", item 6; 5.7): the function
/// created in the capability's database by its DDL role, which so owns it, only if absent — never
/// <c>CREATE OR REPLACE</c>, which would change a frozen version under the running replicas silently; if present, its
/// header and its whole body must be exactly ours. <c>EXECUTE</c> for the runtime role only. Run after
/// <see cref="GenerationHistorySchema"/> (the schema <c>kernel</c>). Idempotent.
/// </summary>
public sealed class ReaperFunction
{
    private readonly PgRole _runtimeRole;

    /// <param name="runtimeRole">The capability's runtime role; a DDL role is refused.</param>
    public ReaperFunction(PgRole runtimeRole)
    {
        ArgumentNullException.ThrowIfNull(runtimeRole);
        if (runtimeRole.Type != RoleType.RuntimeRole)
        {
            throw new ArgumentException($"{runtimeRole} is a {runtimeRole.Type}: EXECUTE goes to the runtime role", nameof(runtimeRole));
        }

        _runtimeRole = runtimeRole;
    }

    /// <param name="asDdlRole">An open connection to the capability's database, acting as its DDL role.</param>
    /// <exception cref="FrozenFunctionChangedException">The function in the database is not exactly ours.</exception>
    public async Task EnsureAsync(NpgsqlConnection asDdlRole, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(asDdlRole);
        var present = await ReadAsync(asDdlRole, cancellationToken);
        if (present is null)
        {
            await ExecuteAsync(asDdlRole, Reaper.Text, cancellationToken);
        }
        else if (Reaper.FindDifference(present, Reaper.BodyOf(Reaper.Text)) is { } difference)
        {
            throw new FrozenFunctionChangedException(
                $"{Reaper.Function}: {difference}. The function is frozen: restore its text in code, or create " +
                $"{Reaper.Function}_v2 beside it (Kernel spec 4.11, the reaper, item 6)");
        }

        // PostgreSQL grants EXECUTE on a new function to PUBLIC: without the REVOKE any role that may connect could call it.
        await ExecuteAsync(asDdlRole, $"REVOKE EXECUTE ON FUNCTION {Reaper.Signature} FROM PUBLIC", cancellationToken);
        await ExecuteAsync(asDdlRole, $"GRANT EXECUTE ON FUNCTION {Reaper.Signature} TO {_runtimeRole.Name}", cancellationToken);
    }

    private static async Task<CatalogFunction?> ReadAsync(NpgsqlConnection connection, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            SELECT pg_get_function_identity_arguments(p.oid), pg_get_function_result(p.oid), l.lanname, p.prosecdef, p.prosrc
              FROM pg_catalog.pg_proc AS p
              JOIN pg_catalog.pg_language AS l ON l.oid = p.prolang
             WHERE p.oid = pg_catalog.to_regprocedure(@signature)
            """,
            connection);
        command.Parameters.AddWithValue("signature", Reaper.Signature);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        return await reader.ReadAsync(cancellationToken)
            ? new CatalogFunction(reader.GetString(0), reader.GetString(1), reader.GetString(2), reader.GetBoolean(3), reader.GetString(4))
            : null;
    }

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }
}
