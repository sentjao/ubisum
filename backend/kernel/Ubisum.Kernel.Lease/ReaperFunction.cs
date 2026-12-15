using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The Kernel's part of the roles step for the reaper (Kernel spec 4.11, "The reaper", item 6; 5.7): the function
/// created in the capability's database by its DDL role, which so owns it, only if absent; if present, left as it is —
/// frozen, never replaced (the author, 15.12: the rule in its file and its pinned hash are the guard). <c>EXECUTE</c>
/// for the runtime role only. Run after <see cref="GenerationHistorySchema"/> (the schema <c>kernel</c>). Idempotent.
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
    public async Task EnsureAsync(NpgsqlConnection asDdlRole, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(asDdlRole);
        if (!await ExistsAsync(asDdlRole, cancellationToken))
        {
            await ExecuteAsync(asDdlRole, Reaper.Text, cancellationToken);
        }

        // PostgreSQL grants EXECUTE on a new function to PUBLIC: without the REVOKE any role that may connect could call it.
        await ExecuteAsync(asDdlRole, $"REVOKE EXECUTE ON FUNCTION {Reaper.Signature} FROM PUBLIC", cancellationToken);
        await ExecuteAsync(asDdlRole, $"GRANT EXECUTE ON FUNCTION {Reaper.Signature} TO {_runtimeRole.Name}", cancellationToken);
    }

    private static async Task<bool> ExistsAsync(NpgsqlConnection connection, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand("SELECT pg_catalog.to_regprocedure(@signature) IS NOT NULL", connection);
        command.Parameters.AddWithValue("signature", Reaper.Signature);
        return (bool)(await command.ExecuteScalarAsync(cancellationToken))!;
    }

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }
}
