using Npgsql;
using Testcontainers.PostgreSql;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The scenarios' PostgreSQL 18: one fresh container for the whole run (Testcontainers), the generation history
/// created from the spike's own sql/generations.sql, and what a scenario does to the database from outside the
/// replicas - the history reset and read, the lease's holders, a session killed.
/// </summary>
public sealed class SpikeDatabase : IAsyncLifetime
{
    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();

    public string ConnectionString => _container.GetConnectionString();

    public async ValueTask InitializeAsync()
    {
        await _container.StartAsync(CancellationToken.None);
        var generations = await File.ReadAllTextAsync(
            Path.Combine(AppContext.BaseDirectory, "sql", "generations.sql"), CancellationToken.None);
        await ExecuteAsync(generations);
    }

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>
    /// The previous scenario's sessions are closed, but a backend ends a moment after its client: waits until no
    /// session holds the lease's key, so that a scenario begins on a free lease.
    /// </summary>
    public async Task WaitUntilNobodyHoldsTheLeaseAsync()
    {
        var deadline = DateTimeOffset.Now + TimeSpan.FromSeconds(10);
        while ((await LeaseHoldersAsync()).Count > 0)
        {
            if (DateTimeOffset.Now > deadline)
            {
                Assert.Fail($"the lease is still held: {string.Join(", ", await LeaseHoldersAsync())}");
            }

            await Task.Delay(TimeSpan.FromMilliseconds(50), CancellationToken.None);
        }
    }

    /// <summary>The server stops answering (docker pause): its sockets stay open, nothing comes back.</summary>
    public Task PauseAsync() => _container.PauseAsync(CancellationToken.None);

    /// <summary>The server answers again.</summary>
    public Task UnpauseAsync() => _container.UnpauseAsync(CancellationToken.None);

    /// <summary>An empty generation history before a scenario.</summary>
    public Task ResetHistoryAsync() => ExecuteAsync("TRUNCATE kernel.kernel_generations");

    /// <summary>
    /// Kills only the replica's lease session, from outside (pg_terminate_backend) - the process lives on and must
    /// notice by itself. Returns the session's PID.
    /// </summary>
    public async Task<int> TerminateSessionOfAsync(string replica)
    {
        await using var connection = await OpenAsync();
        await using var command = new NpgsqlCommand(
            "SELECT pid, pg_terminate_backend(pid) FROM pg_stat_activity WHERE application_name = @replica",
            connection);
        command.Parameters.AddWithValue("replica", replica);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        Assert.True(await reader.ReadAsync(CancellationToken.None), $"no session of {replica}");
        var pid = reader.GetInt32(0);
        Assert.True(reader.GetBoolean(1), $"pg_terminate_backend({pid}) of {replica} returned false");
        Assert.False(await reader.ReadAsync(CancellationToken.None), $"more than one session of {replica}");
        return pid;
    }

    /// <summary>Who holds the lease's key 42 now: each replica's modes, as sql/lease-sessions.sql shows them.</summary>
    public async Task<IReadOnlyDictionary<string, string>> LeaseHoldersAsync()
    {
        await using var connection = await OpenAsync();
        await using var command = new NpgsqlCommand(
            """
            SELECT a.application_name, string_agg(l.mode, ' + ' ORDER BY l.mode)
            FROM pg_locks l
            JOIN pg_stat_activity a ON a.pid = l.pid
            WHERE l.locktype = 'advisory' AND l.database = a.datid
              AND l.classid = 0 AND l.objid = 42 AND l.objsubid = 1 AND l.granted
            GROUP BY a.application_name
            """,
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var holders = new Dictionary<string, string>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            holders[reader.GetString(0)] = reader.GetString(1);
        }

        return holders;
    }

    /// <summary>The generation history's rows, oldest stamp first.</summary>
    public async Task<IReadOnlyList<HistoryRow>> HistoryAsync()
    {
        await using var connection = await OpenAsync();
        await using var command = new NpgsqlCommand(
            "SELECT stamp, revision, app_version, state, first_activating_at, active_at FROM kernel.kernel_generations ORDER BY stamp",
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var rows = new List<HistoryRow>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            rows.Add(new HistoryRow(
                Stamp: reader.GetString(0),
                Revision: reader.GetString(1),
                AppVersion: reader.GetString(2),
                State: reader.GetString(3),
                FirstActivatingAt: reader.IsDBNull(4) ? null : reader.GetDateTime(4),
                ActiveAt: reader.IsDBNull(5) ? null : reader.GetDateTime(5)));
        }

        return rows;
    }

    /// <summary>The row of one generation; fails the scenario if it is not there.</summary>
    public async Task<HistoryRow> RowOfAsync(Generation generation) =>
        Assert.Single(await HistoryAsync(), row => row.Stamp == generation.Stamp);

    private async Task ExecuteAsync(string sql)
    {
        await using var connection = await OpenAsync();
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(CancellationToken.None);
    }

    private async Task<NpgsqlConnection> OpenAsync()
    {
        var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        return connection;
    }
}

/// <summary>One row of kernel.kernel_generations, as a scenario asserts it.</summary>
public sealed record HistoryRow(
    string Stamp, string Revision, string AppVersion, string State, DateTime? FirstActivatingAt, DateTime? ActiveAt);

/// <summary>Every scenario class shares the one container and runs one at a time: the timings stay honest.</summary>
[CollectionDefinition(Name)]
public sealed class SpikeDatabaseCollection : ICollectionFixture<SpikeDatabase>
{
    public const string Name = "PostgreSQL 18";
}
