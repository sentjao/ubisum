using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The Kernel's part of the roles step (Kernel spec 5.7; 4.11, "The generation", item 3): the schema <c>kernel</c> and
/// the generation history, created in the capability's database by its DDL role, which so owns them, and the runtime
/// role's grants on them. The roles step itself — the roles, the database, the roles' settings — belongs to
/// <c>Ubisum.Kernel.Hosting</c>; it calls this on its connection after <c>SET ROLE</c> to the DDL role. Idempotent.
/// </summary>
public sealed class GenerationHistorySchema
{
    private readonly PgRole _runtimeRole;

    /// <param name="runtimeRole">The capability's runtime role; a DDL role is refused.</param>
    public GenerationHistorySchema(PgRole runtimeRole)
    {
        ArgumentNullException.ThrowIfNull(runtimeRole);
        if (runtimeRole.Type != RoleType.RuntimeRole)
        {
            throw new ArgumentException($"{runtimeRole} is a {runtimeRole.Type}: the grants go to the runtime role", nameof(runtimeRole));
        }

        _runtimeRole = runtimeRole;
    }

    /// <summary>The table's SQL, frozen like the wire (1.4): additive changes only.</summary>
    public static string Sql { get; } = KernelSql.Read("kernel_generations.sql");

    /// <summary>
    /// Creates what is absent and grants the runtime role <c>USAGE</c> on the schema and <c>SELECT</c>,
    /// <c>INSERT</c>, <c>UPDATE</c> on the table — no <c>DELETE</c>: the history only grows.
    /// </summary>
    /// <param name="asDdlRole">An open connection to the capability's database, acting as its DDL role.</param>
    public async Task EnsureAsync(NpgsqlConnection asDdlRole, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(asDdlRole);
        await ExecuteAsync(asDdlRole, Sql, cancellationToken);
        await ExecuteAsync(asDdlRole, $"GRANT USAGE ON SCHEMA kernel TO {_runtimeRole.Name}", cancellationToken);
        await ExecuteAsync(asDdlRole, $"GRANT SELECT, INSERT, UPDATE ON kernel.kernel_generations TO {_runtimeRole.Name}", cancellationToken);
    }

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }
}
