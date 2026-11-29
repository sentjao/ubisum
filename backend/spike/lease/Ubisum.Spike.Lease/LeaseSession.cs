using System.Data;
using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>
/// What a replica does on the lease's own connection for the candidate loop, the activation and the heartbeat
/// (Kernel spec 4.11, the lease, items 2-3; "The reaper"): the reaper's call, the two try-functions, a release, the
/// heartbeat's look at pg_locks, the session's end. An interface, so that the loop's orchestration is unit-tested
/// against a mock (1.7: a class at an I/O boundary is an injected instance with an interface).
/// </summary>
public interface ILeaseSession
{
    /// <summary>The backend (the server's process) this session reached; the heartbeat's check expects this one.</summary>
    int Backend { get; }

    /// <summary>
    /// False once the session has ended - closed after a failed call or a lost lease, broken, or killed: nothing more
    /// is done on it, and the server has freed every lock it held (4.11, the lease, item 6).
    /// </summary>
    bool IsOpen { get; }

    /// <summary>
    /// The reaper (4.11, "The reaper"): ends every session of each process that holds the lease's key and has been
    /// silent for longer than <paramref name="silence"/> - never this session's own process. A row per session.
    /// </summary>
    Task<IReadOnlyList<ReapedSession>> TerminateSilentHoldersAsync(TimeSpan silence, CancellationToken cancellationToken);

    /// <summary>One try-function: the lock's handle, or null when refused. Never a blocking call (4.11, the lease, item 3).</summary>
    Task<LeaseLock?> TryTakeAsync(LeaseMode mode, CancellationToken cancellationToken);

    /// <summary>One release of this mode; false when this session held no such lock. Called only by <see cref="LeaseLock"/>.</summary>
    Task<bool> ReleaseAsync(LeaseMode mode, CancellationToken cancellationToken);

    /// <summary>The heartbeat's look at pg_locks: the backend reached and the modes it holds on the lease's key.</summary>
    Task<LeaseObservation> ObserveAsync(TimeSpan timeout);

    /// <summary>Ends the session: the connection closed, every lock it held freed by the server. Later calls do nothing.</summary>
    Task EndAsync();
}

/// <summary>
/// The lease's own connection - not pooled, direct, autocommit (4.11, the lease, item 2) - and the one door to it:
/// every call goes through <see cref="CallAsync{T}"/>, and <b>any failed call ends the session</b> at once - the
/// connection closed, never a call retried on it. A session-level advisory lock is not released by a rollback, so a
/// call that failed after a granted try could leave a lock the code does not know of; only the session's end frees
/// every lock (4.11, the lease, item 3). A cancellation is no failure: a stopped replica still releases what it holds.
/// </summary>
/// <param name="lease">The lease's connection, already open; its owner disposes it.</param>
/// <param name="identity">The process's identity, the connection's Application Name - the reaper's <c>me</c>.</param>
/// <param name="journal">Where a lock's handle reports a release that found no lock (a bug).</param>
/// <param name="killed">The spike's kill: the process's death - from then on nothing is done on the session.</param>
public sealed class LeaseSession(
    NpgsqlConnection lease, ProcessIdentity identity, Journal journal, CancellationToken killed = default) : ILeaseSession
{
    /// <summary>The lease's key: in the Kernel a fixed constant per capability, distinct from the migration lock's.</summary>
    public const long LeaseKey = 42;

    private volatile bool _ended;

    public int Backend { get; } = lease.ProcessID;

    public bool IsOpen => !_ended && !killed.IsCancellationRequested && lease.FullState == ConnectionState.Open;

    public Task<IReadOnlyList<ReapedSession>> TerminateSilentHoldersAsync(TimeSpan silence, CancellationToken cancellationToken) =>
        CallAsync<IReadOnlyList<ReapedSession>>(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand(
                    $"SELECT application_name, pid, outcome FROM {Reaper.Function}(@silence, @me)", connection);
                command.Parameters.AddWithValue("silence", silence);
                command.Parameters.AddWithValue("me", identity.Value);
                await using var reader = await command.ExecuteReaderAsync(token);
                var reaped = new List<ReapedSession>();
                while (await reader.ReadAsync(token))
                {
                    reaped.Add(new ReapedSession(reader.GetString(0), reader.GetInt32(1), reader.GetString(2)));
                }

                return reaped;
            },
            cancellationToken);

    public async Task<LeaseLock?> TryTakeAsync(LeaseMode mode, CancellationToken cancellationToken) =>
        await CallLockFunctionAsync(TryFunction(mode), cancellationToken) ? new LeaseLock(this, mode, journal) : null;

    public Task<bool> ReleaseAsync(LeaseMode mode, CancellationToken cancellationToken) =>
        CallLockFunctionAsync(ReleaseFunction(mode), cancellationToken);

    /// <summary>
    /// Granted locks on the lease's key held by the backend this connection reached, in this database. A mode taken
    /// twice shows once (locks stack inside the session); a second mode shows as a second row.
    /// </summary>
    public Task<LeaseObservation> ObserveAsync(TimeSpan timeout) =>
        CallAsync(
            async (connection, _) =>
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
                    connection);
                command.Parameters.AddWithValue("key", LeaseKey);
                command.CommandTimeout = (int)timeout.TotalSeconds;
                await using var reader = await command.ExecuteReaderAsync();
                await reader.ReadAsync();
                return new LeaseObservation(Backend: reader.GetInt32(0), Modes: reader.GetFieldValue<string[]>(1));
            },
            CancellationToken.None);

    public async Task EndAsync()
    {
        if (_ended)
        {
            return;
        }

        _ended = true;
        try
        {
            await lease.CloseAsync();
        }
        catch (Exception failed)
        {
            // The connection is given up either way: a socket that fails to close is a broken one, and the server
            // ends a session whose client is gone.
            journal.Note($"the lease's connection did not close cleanly ({failed.GetType().Name}: {failed.Message})");
        }
    }

    /// <summary>
    /// The one door to the lease's connection - for this class and for <see cref="GenerationHistory"/>, whose rows live
    /// on the same session: a call that fails ends the session, then the failure goes on to the caller.
    /// </summary>
    public async Task<T> CallAsync<T>(Func<NpgsqlConnection, CancellationToken, Task<T>> call, CancellationToken cancellationToken)
    {
        try
        {
            return await call(lease, cancellationToken);
        }
        catch (Exception failed) when (failed is not OperationCanceledException)
        {
            await EndAsync();
            throw;
        }
    }

    /// <summary>The same door, for a call that returns nothing.</summary>
    public Task CallAsync(Func<NpgsqlConnection, CancellationToken, Task> call, CancellationToken cancellationToken) =>
        CallAsync<bool>(
            async (connection, token) =>
            {
                await call(connection, token);
                return true;
            },
            cancellationToken);

    private Task<bool> CallLockFunctionAsync(string function, CancellationToken cancellationToken) =>
        CallAsync(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand($"SELECT {function}(@key)", connection);
                command.Parameters.AddWithValue("key", LeaseKey);
                return (bool)(await command.ExecuteScalarAsync(token))!;
            },
            cancellationToken);

    private static string TryFunction(LeaseMode mode) =>
        mode == LeaseMode.Exclusive ? "pg_try_advisory_lock" : "pg_try_advisory_lock_shared";

    private static string ReleaseFunction(LeaseMode mode) =>
        mode == LeaseMode.Exclusive ? "pg_advisory_unlock" : "pg_advisory_unlock_shared";
}
