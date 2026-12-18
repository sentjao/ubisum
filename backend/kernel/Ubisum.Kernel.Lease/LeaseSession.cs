using System.Data;
using System.Diagnostics;
using Microsoft.Extensions.Logging;
using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// What a replica does on the lease's own connection for the candidate loop, the activation and the heartbeat (Kernel
/// spec 4.11, the lease, items 2–3; "The reaper"). An interface, so that the orchestration around it is unit-tested
/// against a mock (1.7: a class at an I/O boundary is an injected instance with an interface).
/// </summary>
public interface ILeaseSession
{
    /// <summary>The backend (the server's process) this session reached; the heartbeat's check expects this one.</summary>
    int Backend { get; }

    /// <summary>
    /// False once the session has ended — closed after a failed call or a lost lease, or broken: nothing more is done
    /// on it, and the server has freed every lock it held (4.11, the lease, item 6).
    /// </summary>
    bool IsOpen { get; }

    /// <summary>
    /// The reaper (4.11, "The reaper"): ends every session of each process that holds the lease's key and has been
    /// silent for longer than <paramref name="silence"/> — never this session's own process. A row per session, each
    /// also logged as a <c>Warning</c>.
    /// </summary>
    Task<IReadOnlyList<ReapedSession>> TerminateSilentHoldersAsync(
        TimeSpan silence,
        CancellationToken cancellationToken);

    /// <summary>One try-function: the lock's handle, or null when refused. Never a blocking call (4.11, the lease, item 3).</summary>
    Task<LeaseLock?> TryTakeAsync(LeaseMode mode, CancellationToken cancellationToken);

    /// <summary>One release of this mode; false when this session held no such lock. Called only by <see cref="LeaseLock"/>.</summary>
    Task<bool> ReleaseAsync(LeaseMode mode, CancellationToken cancellationToken);

    /// <summary>The heartbeat's look at <c>pg_locks</c>: the backend reached and the modes it holds on the lease's key.</summary>
    Task<LeaseObservation> ObserveAsync(TimeSpan timeout);

    /// <summary>Ends the session: the connection closed, every lock it held freed by the server. Later calls do nothing.</summary>
    Task EndAsync();
}

/// <summary>
/// The lease's own connection — not pooled, direct, autocommit (4.11, the lease, item 2) — and the one door to it: every
/// call goes through <see cref="CallAsync{T}"/>, and <b>any failed call ends the session</b> at once, the connection
/// closed, never a call retried on it. A session-level advisory lock is not released by a rollback, so a call that
/// failed after a granted try could leave a lock the code does not know of; only the session's end frees every lock
/// (4.11, the lease, item 3). A cancellation is no failure: a stopped replica still releases what it holds.
/// </summary>
/// <param name="lease">The lease's connection, already open (<c>Pooling=false</c>); its owner disposes it.</param>
/// <param name="identity">The process's identity, the connection's Application Name: the reaper's <c>me</c>.</param>
/// <param name="log">The reaper's ended sessions (<c>Warning</c>); a lock's handle's release that found no lock (a bug).</param>
public sealed class LeaseSession(NpgsqlConnection lease, ProcessIdentity identity, ILogger log) : ILeaseSession
{
    private volatile bool _ended;

    public int Backend { get; } = lease.ProcessID;

    public bool IsOpen => !_ended && lease.FullState == ConnectionState.Open;

    public Task<IReadOnlyList<ReapedSession>> TerminateSilentHoldersAsync(
        TimeSpan silence,
        CancellationToken cancellationToken) =>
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
                    reaped.Add(new ReapedSession(
                        ApplicationName: reader.GetString(reader.GetOrdinal("application_name")),
                        Pid: reader.GetInt32(reader.GetOrdinal("pid")),
                        Outcome: reader.GetString(reader.GetOrdinal("outcome"))));
                }

                // Read to the end first, then logged: never seen in a calm system (4.11, the reaper, item 7).
                foreach (var ended in reaped)
                {
                    log.TerminatedSilentHolderWarn(ended.ApplicationName, ended.Pid, silence, ended.Outcome);
                }

                return reaped;
            },
            cancellationToken);

    public async Task<LeaseLock?> TryTakeAsync(LeaseMode mode, CancellationToken cancellationToken) =>
        await CallLockFunctionAsync(TryFunction(mode), cancellationToken) ? new LeaseLock(this, mode, log) : null;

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
                    SELECT pg_catalog.pg_backend_pid() AS backend,
                           coalesce(pg_catalog.array_agg(l.mode ORDER BY l.mode), '{}') AS modes
                      FROM pg_catalog.pg_locks AS l
                     WHERE l.locktype = 'advisory'
                       AND l.database = (SELECT d.oid
                                           FROM pg_catalog.pg_database AS d
                                          WHERE d.datname = pg_catalog.current_database())
                       AND l.classid = (@key >> 32)::oid
                       AND l.objid = (@key & 4294967295)::oid
                       AND l.objsubid = 1
                       AND l.pid = pg_catalog.pg_backend_pid()
                       AND l.granted
                    """,
                    connection);
                command.Parameters.AddWithValue("key", AdvisoryLockKeys.Lease);
                command.CommandTimeout = (int)Math.Ceiling(timeout.TotalSeconds);
                await using var reader = await command.ExecuteReaderAsync();
                await reader.ReadAsync();
                return new LeaseObservation(
                    Backend: reader.GetInt32(reader.GetOrdinal("backend")),
                    Modes: reader.GetFieldValue<string[]>(reader.GetOrdinal("modes")));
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
            // Given up either way: the server ends a session whose client is gone.
            log.ConnectionDidNotCloseDebug(failed);
        }
    }

    /// <summary>
    /// The one door to the lease's connection — for this class and for the generation history, whose rows are read on
    /// the same session: a call that fails ends the session, then the failure goes on to the caller.
    /// </summary>
    internal async Task<T> CallAsync<T>(
        Func<NpgsqlConnection, CancellationToken, Task<T>> call,
        CancellationToken cancellationToken)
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

    /// <summary>The one door, for a call with no result: through <see cref="CallAsync{T}"/>, so the door stays one.</summary>
    internal Task CallAsync(
        Func<NpgsqlConnection, CancellationToken, Task> call,
        CancellationToken cancellationToken) =>
        CallAsync(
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
                await using var command = new NpgsqlCommand($"SELECT pg_catalog.{function}(@key)", connection);
                command.Parameters.AddWithValue("key", AdvisoryLockKeys.Lease);
                return (bool)(await command.ExecuteScalarAsync(token))!;
            },
            cancellationToken);

    private static string TryFunction(LeaseMode mode) =>
        mode switch
        {
            LeaseMode.Exclusive => "pg_try_advisory_lock",
            LeaseMode.Shared => "pg_try_advisory_lock_shared",
            _ => throw new UnreachableException(),
        };

    private static string ReleaseFunction(LeaseMode mode) =>
        mode switch
        {
            LeaseMode.Exclusive => "pg_advisory_unlock",
            LeaseMode.Shared => "pg_advisory_unlock_shared",
            _ => throw new UnreachableException(),
        };
}
