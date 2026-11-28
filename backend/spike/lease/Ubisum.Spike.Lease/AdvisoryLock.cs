using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>
/// The lease's session-level advisory lock (Kernel spec 4.11, the lease, item 2): taken and released only by
/// the try-functions on the lease's own connection - never a blocking call (item 3).
/// </summary>
public static class AdvisoryLock
{
    /// <summary>The lease's key: in the Kernel a fixed constant per capability, distinct from the migration lock's.</summary>
    public const long LeaseKey = 42;

    public static Task<bool> TryExclusiveAsync(NpgsqlConnection lease, CancellationToken cancellationToken) =>
        CallAsync(lease, "pg_try_advisory_lock", cancellationToken);

    public static Task<bool> TrySharedAsync(NpgsqlConnection lease, CancellationToken cancellationToken) =>
        CallAsync(lease, "pg_try_advisory_lock_shared", cancellationToken);

    public static Task ReleaseExclusiveAsync(NpgsqlConnection lease, CancellationToken cancellationToken) =>
        ReleaseAsync(lease, "pg_advisory_unlock", cancellationToken);

    public static Task ReleaseSharedAsync(NpgsqlConnection lease, CancellationToken cancellationToken) =>
        ReleaseAsync(lease, "pg_advisory_unlock_shared", cancellationToken);

    /// <summary>
    /// The heartbeat's look at pg_locks (4.11, the lease, item 2): the backend this connection reached and the modes
    /// that backend holds on the lease's key - granted, in this database. A mode taken twice shows once (locks
    /// stack inside the session); a second mode shows as a second row.
    /// </summary>
    public static async Task<LeaseObservation> ObserveAsync(NpgsqlConnection lease, TimeSpan timeout)
    {
        await using var command = new NpgsqlCommand(
            """
            SELECT pg_backend_pid(), coalesce(array_agg(mode ORDER BY mode), '{}')
            FROM pg_locks
            WHERE locktype = 'advisory'
              AND database = (SELECT oid FROM pg_database WHERE datname = current_database())
              AND classid = (@key >> 32)::oid
              AND objid = (@key & 4294967295)::oid
              AND objsubid = 1
              AND pid = pg_backend_pid()
              AND granted
            """,
            lease);
        command.Parameters.AddWithValue("key", LeaseKey);
        command.CommandTimeout = (int)timeout.TotalSeconds;
        await using var reader = await command.ExecuteReaderAsync();
        await reader.ReadAsync();
        return new LeaseObservation(Backend: reader.GetInt32(0), Modes: reader.GetFieldValue<string[]>(1));
    }

    private static async Task<bool> CallAsync(NpgsqlConnection lease, string function, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand($"SELECT {function}(@key)", lease);
        command.Parameters.AddWithValue("key", LeaseKey);
        return (bool)(await command.ExecuteScalarAsync(cancellationToken))!;
    }

    // Every acquire is paired with exactly one release (locks stack, spike 57 step 1): releasing a lock this
    // session does not hold is a bug - visible, never ignored.
    private static async Task ReleaseAsync(NpgsqlConnection lease, string function, CancellationToken cancellationToken)
    {
        if (!await CallAsync(lease, function, cancellationToken))
        {
            throw new InvalidOperationException($"{function}({LeaseKey}) returned false: this session did not hold the lock - a bug");
        }
    }
}
