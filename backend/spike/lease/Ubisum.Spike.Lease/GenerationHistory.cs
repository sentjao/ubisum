using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>The start must fail: the replica's generation may not run (Kernel spec 4.11, "The generation", item 4).</summary>
public sealed class StartRefusedException(string message) : Exception(message);

/// <summary>The replica's reads and writes of kernel.kernel_generations.</summary>
public static class GenerationHistory
{
    /// <summary>
    /// The registration at start (4.11, "The generation", item 4): insert the replica's row if its stamp is
    /// absent, read it back, and refuse the start if the stamp belongs to another revision or is older than the
    /// current generation. A row already Activating or Active is never touched. This check runs without the
    /// lock: it only keeps a wrong revision from becoming ready; the check under the lock decides.
    /// </summary>
    public static async Task RegisterAsync(NpgsqlConnection lease, Replica me, CancellationToken cancellationToken)
    {
        await using (var insert = new NpgsqlCommand(
            """
            INSERT INTO kernel.kernel_generations (stamp, revision, app_version, state)
            VALUES (@stamp, @revision, @appVersion, 'Registered')
            ON CONFLICT (stamp) DO NOTHING
            """,
            lease))
        {
            insert.Parameters.AddWithValue("stamp", me.Stamp);
            insert.Parameters.AddWithValue("revision", me.Revision);
            insert.Parameters.AddWithValue("appVersion", me.AppVersion);
            await insert.ExecuteNonQueryAsync(cancellationToken);
        }

        await using (var readBack = new NpgsqlCommand(
            "SELECT revision FROM kernel.kernel_generations WHERE stamp = @stamp",
            lease))
        {
            readBack.Parameters.AddWithValue("stamp", me.Stamp);
            var registeredRevision = (string?)await readBack.ExecuteScalarAsync(cancellationToken);
            if (registeredRevision != me.Revision)
            {
                throw new StartRefusedException(
                    $"the stamp {me.Stamp} is registered to the revision {registeredRevision}, not to {me.Revision}");
            }
        }

        var current = await ReadCurrentAsync(lease, cancellationToken);
        if (current is not null && string.CompareOrdinal(me.Stamp, current.Stamp) < 0)
        {
            throw new StartRefusedException(
                $"the stamp {me.Stamp} is older than the current generation {current.Stamp}");
        }
    }

    /// <summary>The current generation: the newest row Activating or Active; null when there is none.</summary>
    public static async Task<CurrentGeneration?> ReadCurrentAsync(NpgsqlConnection connection, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            SELECT stamp, state FROM kernel.kernel_generations
            WHERE state IN ('Activating', 'Active')
            ORDER BY stamp DESC
            LIMIT 1
            """,
            connection);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        return await reader.ReadAsync(cancellationToken)
            ? new CurrentGeneration(Stamp: reader.GetString(0), State: reader.GetString(1))
            : null;
    }

    /// <summary>
    /// The leader's first write under the exclusive lock (4.11, the lease, items 3-4; the action table): in one
    /// transaction on the lease's connection, the older current generation becomes Superseded and this one
    /// Activating, its first Activating time kept across a repeated activation. In this order, so that at no
    /// statement's end are there two current rows (kernel_generations_one_current).
    /// </summary>
    public static async Task RecordActivatingAsync(NpgsqlConnection lease, Replica me, CancellationToken cancellationToken)
    {
        await using var transaction = await lease.BeginTransactionAsync(cancellationToken);
        await SupersedeOlderCurrentAsync(lease, transaction, me, cancellationToken);
        await MarkActivatingAsync(lease, transaction, me, cancellationToken);
        await transaction.CommitAsync(cancellationToken);
    }

    /// <summary>The leader's last write, after every post-lease step: this generation Active.</summary>
    public static async Task RecordActiveAsync(NpgsqlConnection lease, Replica me, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
            SET state = 'Active', active_at = now()
            WHERE stamp = @stamp AND state = 'Activating'
            """,
            lease);
        command.Parameters.AddWithValue("stamp", me.Stamp);
        ExpectOneRow(await command.ExecuteNonQueryAsync(cancellationToken), "Activating -> Active");
    }

    private static async Task SupersedeOlderCurrentAsync(
        NpgsqlConnection lease, NpgsqlTransaction transaction, Replica me, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
            SET state = 'Superseded', superseded_at = now()
            WHERE state IN ('Activating', 'Active') AND stamp < @stamp
            """,
            lease,
            transaction);
        command.Parameters.AddWithValue("stamp", me.Stamp);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }

    private static async Task MarkActivatingAsync(
        NpgsqlConnection lease, NpgsqlTransaction transaction, Replica me, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            """
            UPDATE kernel.kernel_generations
            SET state = 'Activating', first_activating_at = COALESCE(first_activating_at, now())
            WHERE stamp = @stamp AND state IN ('Registered', 'Activating')
            """,
            lease,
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

/// <summary>The current generation as read: its stamp and its state (Activating or Active).</summary>
public sealed record CurrentGeneration(string Stamp, string State);
