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
}

/// <summary>The current generation as read: its stamp and its state (Activating or Active).</summary>
public sealed record CurrentGeneration(string Stamp, string State);
