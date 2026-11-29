using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>The start must fail: the replica's generation may not run (Kernel spec 4.11, "The generation", item 4).</summary>
public sealed class StartRefusedException(string message) : Exception(message);

/// <summary>The current generation as read: its stamp and its state (Activating or Active).</summary>
public sealed record CurrentGeneration(string Stamp, string State);

/// <summary>
/// The replica's reads and writes of kernel.kernel_generations, on the lease's own session (Kernel spec 4.11, "The
/// generation", items 3-4; the lease, items 3-4). An interface, so that the loop is unit-tested against a mock (1.7).
/// </summary>
public interface IGenerationHistory
{
    /// <summary>
    /// The registration at start (4.11, "The generation", item 4): the replica's row inserted if its stamp is absent,
    /// read back; the start refused (<see cref="StartRefusedException"/>) by <see cref="Registration.FindRefusal"/>.
    /// </summary>
    Task RegisterAsync(Replica me, CancellationToken cancellationToken);

    /// <summary>The current generation: the newest row Activating or Active; null when there is none.</summary>
    Task<CurrentGeneration?> ReadCurrentAsync(CancellationToken cancellationToken);

    /// <summary>The leader's first write under the exclusive lock: the older current generation Superseded, this one Activating.</summary>
    Task RecordActivatingAsync(Replica me, CancellationToken cancellationToken);

    /// <summary>The leader's last write, after every post-lease step: this generation Active.</summary>
    Task RecordActiveAsync(Replica me, CancellationToken cancellationToken);
}

/// <summary>
/// The start's decisions - pure functions (HLD 3.1 principle 12). <see cref="FindForeignRevision"/> runs before any
/// registration; <see cref="FindRefusal"/> on what the registration read back. A stamp registered to another revision, or
/// older than the current generation, may not run. It is made without the lock: it only keeps a wrong revision from
/// becoming ready; the check under the lock decides (4.11, "The generation", item 4).
/// </summary>
public static class Registration
{
    /// <summary>
    /// Before any registration (4.11, "The generation", item 2): a revision created outside our Bicep carries our
    /// KERNEL_REVISION but the platform's other name - it fails at once, whatever the order of starts, having
    /// registered nothing anywhere. The names are compared for equality only; the order comes from the stamp alone.
    /// Null when the names agree.
    /// </summary>
    public static string? FindForeignRevision(Replica me) =>
        me.PlatformRevision == me.Revision
            ? null
            : $"this revision is {me.PlatformRevision}, not {me.Revision} (KERNEL_REVISION): a revision created outside our " +
              "Bicep (the portal, az containerapp update or revision copy) - it registers nothing and never becomes ready";

    /// <summary>Null when the start goes on; otherwise why it is refused.</summary>
    public static string? FindRefusal(Replica me, string? registeredRevision, CurrentGeneration? current) =>
        (registeredRevision, current) switch
        {
            _ when registeredRevision != me.Revision =>
                $"the stamp {me.Stamp} is registered to the revision {registeredRevision}, not to {me.Revision}",
            (_, not null) when string.CompareOrdinal(me.Stamp, current.Stamp) < 0 =>
                $"the stamp {me.Stamp} is older than the current generation {current.Stamp}",
            _ => null,
        };
}

/// <summary>
/// <see cref="IGenerationHistory"/> on the lease's session: every statement through its door
/// (<see cref="LeaseSession.CallAsync{T}"/>), so that a failed one ends the session like any other failed call on it.
/// </summary>
public sealed class GenerationHistory(LeaseSession lease) : IGenerationHistory
{
    public async Task RegisterAsync(Replica me, CancellationToken cancellationToken)
    {
        await InsertIfAbsentAsync(me, cancellationToken);
        var registeredRevision = await ReadRevisionAsync(me.Stamp, cancellationToken);
        var current = await ReadCurrentAsync(cancellationToken);
        if (Registration.FindRefusal(me, registeredRevision, current) is { } refusal)
        {
            throw new StartRefusedException(refusal);
        }
    }

    public Task<CurrentGeneration?> ReadCurrentAsync(CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand(
                    """
                    SELECT stamp, state FROM kernel.kernel_generations
                    WHERE state IN ('Activating', 'Active')
                    ORDER BY stamp DESC
                    LIMIT 1
                    """,
                    connection);
                await using var reader = await command.ExecuteReaderAsync(token);
                return await reader.ReadAsync(token)
                    ? new CurrentGeneration(Stamp: reader.GetString(0), State: reader.GetString(1))
                    : null;
            },
            cancellationToken);

    /// <summary>
    /// In one transaction on the lease's connection, the older current generation becomes Superseded and this one
    /// Activating, its first Activating time kept across a repeated activation. In this order, so that at no
    /// statement's end are there two current rows (kernel_generations_one_current).
    /// </summary>
    public Task RecordActivatingAsync(Replica me, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var transaction = await connection.BeginTransactionAsync(token);
                await SupersedeOlderCurrentAsync(connection, transaction, me, token);
                await MarkActivatingAsync(connection, transaction, me, token);
                await transaction.CommitAsync(token);
            },
            cancellationToken);

    public Task RecordActiveAsync(Replica me, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand(
                    """
                    UPDATE kernel.kernel_generations
                    SET state = 'Active', active_at = now()
                    WHERE stamp = @stamp AND state = 'Activating'
                    """,
                    connection);
                command.Parameters.AddWithValue("stamp", me.Stamp);
                ExpectOneRow(await command.ExecuteNonQueryAsync(token), "Activating -> Active");
            },
            cancellationToken);

    // A row already Activating or Active is never touched.
    private Task InsertIfAbsentAsync(Replica me, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var insert = new NpgsqlCommand(
                    """
                    INSERT INTO kernel.kernel_generations (stamp, revision, app_version, state)
                    VALUES (@stamp, @revision, @appVersion, 'Registered')
                    ON CONFLICT (stamp) DO NOTHING
                    """,
                    connection);
                insert.Parameters.AddWithValue("stamp", me.Stamp);
                insert.Parameters.AddWithValue("revision", me.Revision);
                insert.Parameters.AddWithValue("appVersion", me.AppVersion);
                await insert.ExecuteNonQueryAsync(token);
            },
            cancellationToken);

    private Task<string?> ReadRevisionAsync(string stamp, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var readBack = new NpgsqlCommand(
                    "SELECT revision FROM kernel.kernel_generations WHERE stamp = @stamp", connection);
                readBack.Parameters.AddWithValue("stamp", stamp);
                return (string?)await readBack.ExecuteScalarAsync(token);
            },
            cancellationToken);

    private async Task SupersedeOlderCurrentAsync(
        NpgsqlConnection connection, NpgsqlTransaction transaction, Replica me, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
            SET state = 'Superseded', superseded_at = now()
            WHERE state IN ('Activating', 'Active') AND stamp < @stamp
            """,
            connection,
            transaction);
        command.Parameters.AddWithValue("stamp", me.Stamp);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }

    private async Task MarkActivatingAsync(
        NpgsqlConnection connection, NpgsqlTransaction transaction, Replica me, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
            SET state = 'Activating', first_activating_at = COALESCE(first_activating_at, now())
            WHERE stamp = @stamp AND state IN ('Registered', 'Activating')
            """,
            connection,
            transaction);
        command.Parameters.AddWithValue("stamp", me.Stamp);
        ExpectOneRow(await command.ExecuteNonQueryAsync(cancellationToken), "-> Activating");
    }

    // The row is this replica's own and was read under the exclusive lock: anything but one row is a bug.
    private static void ExpectOneRow(int rows, string transition)
    {
        if (rows != 1)
        {
            throw new InvalidOperationException($"{transition}: {rows} rows changed, expected 1 - a bug");
        }
    }
}
