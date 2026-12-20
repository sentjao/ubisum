using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The migration lock, held on the DDL connection (Kernel spec 11.1; row 1.12b, point 5a; the author, 20.12): the
/// session-level advisory lock <see cref="AdvisoryLockKeys.Migration"/>, the same in every capability's database, which
/// the start's migration, post-lease step 0 and the roles step take in turn. Taken by <see cref="TakeAsync"/>, released
/// by its disposal — held through <c>await using</c>. The DDL connection is unpooled and closed right after, so a
/// failed unlock still frees it.
/// </summary>
internal sealed class MigrationLock : IAsyncDisposable
{
    private readonly NpgsqlConnection _connection;

    private MigrationLock(NpgsqlConnection connection) => _connection = connection;

    /// <summary>
    /// Queues for the lock until it is had (<see cref="MigrationLockWait"/>): each wait within the DDL role's
    /// <c>lock_timeout</c>, then an <c>Information</c> line and a pause of 1 s. The caller owns what it returns and
    /// disposes it.
    /// </summary>
    /// <param name="connection">The DDL connection, open, outside any transaction.</param>
    /// <param name="capability">The capability's name, as the lines name it.</param>
    /// <param name="log">The host's lines.</param>
    /// <param name="time">The pause's clock (Kernel spec 3.1).</param>
    /// <param name="cancellationToken">The host's start.</param>
    public static async Task<MigrationLock> TakeAsync(
        NpgsqlConnection connection,
        string capability,
        ILogger log,
        TimeProvider time,
        CancellationToken cancellationToken)
    {
        while (true)
        {
            try
            {
                await ExecuteAsync(connection, "SELECT pg_catalog.pg_advisory_lock(@key)", cancellationToken);
                return new MigrationLock(connection);
            }
            catch (PostgresException timedOut) when (MigrationLockWait.Decide(timedOut) == MigrationLockWaitAction.Retry)
            {
                log.WaitingForMigrationLockInfo(capability, MigrationLockWait.RetryAfter.TotalSeconds);
                await Task.Delay(MigrationLockWait.RetryAfter, time, cancellationToken);
            }
        }
    }

    /// <summary>The lock released; the connection itself is the caller's.</summary>
    public async ValueTask DisposeAsync() =>
        await ExecuteAsync(_connection, "SELECT pg_catalog.pg_advisory_unlock(@key)", CancellationToken.None);

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        command.Parameters.AddWithValue("key", AdvisoryLockKeys.Migration);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }
}
