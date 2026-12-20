using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// <see cref="IGenerationHistory"/> and <see cref="IGenerationWrites"/> on the lease's session: every statement
/// through its one door (<see cref="LeaseSession.CallAsync{T}"/>, or its overload with no result), so that a failed
/// one ends the session like any other failed call on it. Columns are read by name, never by position.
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
        lease.CallAsync(ReadCurrentOnAsync, cancellationToken);

    /// <summary>
    /// The current generation — the newest row Activating or Active, null when there is none — read on
    /// <paramref name="connection"/>: the lease's one reader of it, also run by the start's migration on its DDL
    /// connection under the migration lock (Kernel spec 11.1, the re-read; the author, 20.12).
    /// </summary>
    /// <param name="connection">An open connection to the capability's database, as either of its roles.</param>
    public static async Task<CurrentGeneration?> ReadCurrentOnAsync(
        NpgsqlConnection connection,
        CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(connection);
        await using var command = new NpgsqlCommand(
            """
            SELECT stamp, state
              FROM kernel.kernel_generations
             WHERE state IN ('Activating', 'Active')
             ORDER BY stamp DESC
             LIMIT 1
            """,
            connection);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        if (!await reader.ReadAsync(cancellationToken))
        {
            return null;
        }

        var stamp = GenerationStamp.Parse(reader.GetString(reader.GetOrdinal("stamp")));
        var state = Enum.Parse<GenerationState>(reader.GetString(reader.GetOrdinal("state")));
        return new CurrentGeneration(stamp, state);
    }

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
                await command.ExecuteNonQueryAsync(token);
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
