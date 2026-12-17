using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The replica's read of <c>kernel.kernel_generations</c>, on the lease's own session (Kernel spec 4.11, "The
/// generation", item 3; the lease, item 3). An interface, so that the candidate loop is unit-tested against a mock
/// (1.7). The writes are <see cref="IGenerationWrites"/>.
/// </summary>
public interface IGenerationHistory
{
    /// <summary>The current generation: the newest row Activating or Active; null when there is none.</summary>
    Task<CurrentGeneration?> ReadCurrentAsync(CancellationToken cancellationToken);
}

/// <summary>
/// The replica's writes of <c>kernel.kernel_generations</c>, on the lease's own session (Kernel spec 4.11, "The
/// generation", item 4; the lease, items 2–3): the registration at start and the activation's two. An interface of
/// its own, so that the activation is unit-tested against a mock — and since a member added to the published
/// <see cref="IGenerationHistory"/> would break its implementers (Package Validation, CP0006).
/// </summary>
public interface IGenerationWrites
{
    /// <summary>
    /// The registration at start (4.11, "The generation", item 4): the replica's row inserted if its stamp is absent
    /// (<c>Registered</c>), then read back. A row already <c>Activating</c> or <c>Active</c> is never touched. Refused —
    /// <see cref="StartRefusedException"/> — by <see cref="Registration.FindRefusal"/>; a refused start keeps its row.
    /// </summary>
    Task RegisterAsync(OwnGeneration own, CancellationToken cancellationToken);

    /// <summary>
    /// The leader's first write under the exclusive lock: the older current generation <c>Superseded</c>, its own
    /// <c>Activating</c> — its first <c>Activating</c> time kept when the steps run again.
    /// </summary>
    Task RecordActivatingAsync(GenerationStamp own, CancellationToken cancellationToken);

    /// <summary>The leader's last write, after every post-lease step: its own generation <c>Active</c>.</summary>
    Task RecordActiveAsync(GenerationStamp own, CancellationToken cancellationToken);
}

/// <summary>
/// <see cref="IGenerationHistory"/> and <see cref="IGenerationWrites"/> on the lease's session: every statement
/// through its one door (<see cref="LeaseSession.CallAsync{T}"/>), so that a failed one ends the session like any
/// other failed call on it. Columns are read by name, never by position.
/// </summary>
public sealed class GenerationHistory(LeaseSession lease) : IGenerationHistory, IGenerationWrites
{
    public async Task RegisterAsync(OwnGeneration own, CancellationToken cancellationToken)
    {
        await InsertIfAbsentAsync(own, cancellationToken);
        var registeredRevision = await ReadRevisionAsync(own.Stamp, cancellationToken);
        var current = await ReadCurrentAsync(cancellationToken);
        if (Registration.FindRefusal(own, registeredRevision, current) is { } refusal)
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
                    SELECT stamp, state
                      FROM kernel.kernel_generations
                     WHERE state IN ('Activating', 'Active')
                     ORDER BY stamp DESC
                     LIMIT 1
                    """,
                    connection);
                await using var reader = await command.ExecuteReaderAsync(token);
                if (!await reader.ReadAsync(token))
                {
                    return null;
                }

                var stamp = GenerationStamp.Parse(reader.GetString(reader.GetOrdinal("stamp")));
                var state = Enum.Parse<GenerationState>(reader.GetString(reader.GetOrdinal("state")));
                return new CurrentGeneration(stamp, state);
            },
            cancellationToken);

    /// <summary>
    /// One transaction, inside one call: the older current generation first, then its own — so that at no commit are
    /// there two current rows (<c>kernel_generations_one_current</c>, checked at the commit).
    /// </summary>
    public Task RecordActivatingAsync(GenerationStamp own, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var transaction = await connection.BeginTransactionAsync(token);
                await SupersedeOlderCurrentAsync(connection, transaction, own, token);
                await MarkActivatingAsync(connection, transaction, own, token);
                await transaction.CommitAsync(token);
                return true;
            },
            cancellationToken);

    public Task RecordActiveAsync(GenerationStamp own, CancellationToken cancellationToken) =>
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
                command.Parameters.AddWithValue("stamp", own.ToString());
                ExpectOneRow(await command.ExecuteNonQueryAsync(token), "Activating -> Active");
                return true;
            },
            cancellationToken);

    private Task InsertIfAbsentAsync(OwnGeneration own, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand(
                    """
                    INSERT INTO kernel.kernel_generations (stamp, revision, app_version, state)
                    VALUES (@stamp, @revision, @appVersion, 'Registered')
                    ON CONFLICT (stamp) DO NOTHING
                    """,
                    connection);
                command.Parameters.AddWithValue("stamp", own.Stamp.ToString());
                command.Parameters.AddWithValue("revision", own.Revision);
                command.Parameters.AddWithValue("appVersion", own.AppVersion);
                return await command.ExecuteNonQueryAsync(token);
            },
            cancellationToken);

    private Task<string> ReadRevisionAsync(GenerationStamp stamp, CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand(
                    "SELECT revision FROM kernel.kernel_generations WHERE stamp = @stamp",
                    connection);
                command.Parameters.AddWithValue("stamp", stamp.ToString());
                await using var reader = await command.ExecuteReaderAsync(token);
                if (!await reader.ReadAsync(token))
                {
                    throw new InvalidOperationException(
                        $"the row of the stamp {stamp} just inserted is absent - a bug");
                }

                return reader.GetString(reader.GetOrdinal("revision"));
            },
            cancellationToken);

    private static async Task SupersedeOlderCurrentAsync(
        NpgsqlConnection connection,
        NpgsqlTransaction transaction,
        GenerationStamp own,
        CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
               SET state = 'Superseded', superseded_at = now()
             WHERE state IN ('Activating', 'Active') AND stamp < @stamp
            """,
            connection,
            transaction);
        command.Parameters.AddWithValue("stamp", own.ToString());
        await command.ExecuteNonQueryAsync(cancellationToken);
    }

    private static async Task MarkActivatingAsync(
        NpgsqlConnection connection,
        NpgsqlTransaction transaction,
        GenerationStamp own,
        CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
               SET state = 'Activating', first_activating_at = coalesce(first_activating_at, now())
             WHERE stamp = @stamp AND state IN ('Registered', 'Activating')
            """,
            connection,
            transaction);
        command.Parameters.AddWithValue("stamp", own.ToString());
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
