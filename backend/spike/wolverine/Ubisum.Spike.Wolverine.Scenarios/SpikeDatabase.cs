using Npgsql;
using Testcontainers.PostgreSql;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// The scenarios' PostgreSQL 18: one fresh container for the whole run; each scenario gets a message store of its own (a
/// schema of its own), so no scenario sees another's envelopes or nodes.
/// </summary>
public sealed class SpikeDatabase : IAsyncLifetime
{
    private readonly PostgreSqlContainer _container = new PostgreSqlBuilder("postgres:18").Build();
    private int _schemas;

    public string ConnectionString => _container.GetConnectionString();

    public ValueTask InitializeAsync() => new(_container.StartAsync(CancellationToken.None));

    public ValueTask DisposeAsync() => _container.DisposeAsync();

    /// <summary>A new, empty message store's schema.</summary>
    public string NewSchema() => $"scene{Interlocked.Increment(ref _schemas)}";

    /// <summary>A new deployment's databases (step 3): Wolverine's main store and one per capability, all empty.</summary>
    public async Task<string> NewDatabasesAsync()
    {
        var prefix = NewSchema();
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        foreach (var database in new[] { "host", "incident", "evidence" })
        {
            await using var command = new NpgsqlCommand($"CREATE DATABASE {prefix}_{database}", connection);
            await command.ExecuteNonQueryAsync(CancellationToken.None);
        }

        return prefix;
    }

    /// <summary>The messages in one database's inbox: each one's type (its short name), status and owner, oldest first.</summary>
    public static async Task<IReadOnlyList<(string Type, string Status, int Owner)>> InboxAsync(string connectionString, string schema)
    {
        await using var connection = new NpgsqlConnection(connectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"SELECT message_type, status, owner_id FROM {schema}.wolverine_incoming_envelopes ORDER BY id", connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var rows = new List<(string, string, int)>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            rows.Add((reader.GetString(0).Split('.')[^1], reader.GetString(1), reader.GetInt32(2)));
        }

        return rows;
    }

    /// <summary>One number from one database.</summary>
    public static async Task<long> CountAsync(string connectionString, string sql)
    {
        await using var connection = new NpgsqlConnection(connectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(sql, connection);
        return Convert.ToInt64(await command.ExecuteScalarAsync(CancellationToken.None));
    }

    /// <summary>The server's open connections per database whose name starts with the prefix.</summary>
    public async Task<IReadOnlyList<(string Database, long Connections)>> ConnectionsAsync(string prefix)
    {
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"SELECT datname, count(*) FROM pg_stat_activity WHERE datname LIKE '{prefix}\\_%' GROUP BY datname ORDER BY datname",
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var rows = new List<(string, long)>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            rows.Add((reader.GetString(0), reader.GetInt64(1)));
        }

        return rows;
    }

    /// <summary>
    /// Who holds the connections to a deployment's databases (the budget of Kernel spec 5.9): per database, the sessions
    /// grouped by application name, state, whether they hold an advisory lock and the start of their last query.
    /// </summary>
    public async Task<IReadOnlyList<string>> ConnectionDetailsAsync(string prefix)
    {
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"""
            SELECT a.datname,
                   coalesce(nullif(a.application_name, ''), '-'),
                   coalesce(a.state, '-'),
                   EXISTS (SELECT 1 FROM pg_locks l WHERE l.pid = a.pid AND l.locktype = 'advisory' AND l.granted),
                   left(regexp_replace(coalesce(a.query, ''), '\s+', ' ', 'g'), 90),
                   count(*)
            FROM pg_stat_activity a
            WHERE a.datname LIKE '{prefix}\_%'
            GROUP BY 1, 2, 3, 4, 5
            ORDER BY 1, 2, 3, 4, 5
            """,
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var rows = new List<string>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            var advisory = reader.GetBoolean(3) ? ", holds an advisory lock" : "";
            rows.Add($"{reader.GetString(0)}: {reader.GetInt64(5)} x '{reader.GetString(1)}', {reader.GetString(2)}{advisory} - {reader.GetString(4)}");
        }

        return rows;
    }

    /// <summary>
    /// The sessions holding an advisory lock under Wolverine's own name for its lock connection
    /// (<c>wolverine-advisory-lock:…</c>, set by Wolverine with <c>set_config</c>) in the scenarios' database: the
    /// leader's lock of a main store (its id the schema name's hash, Wolverine 6.66.0's PostgresqlNodePersistence).
    /// </summary>
    public async Task<IReadOnlyList<int>> LeaderLockHoldersAsync()
    {
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            """
            SELECT DISTINCT a.pid
            FROM pg_stat_activity a
            JOIN pg_locks l ON l.pid = a.pid AND l.locktype = 'advisory' AND l.granted
            WHERE a.datname = current_database() AND a.application_name LIKE 'wolverine-advisory-lock:%'
            ORDER BY a.pid
            """,
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var holders = new List<int>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            holders.Add(reader.GetInt32(0));
        }

        return holders;
    }

    /// <summary>The business messages in a store's inbox: each one's status and owner, oldest first.</summary>
    public async Task<IReadOnlyList<(string Status, int Owner)>> InboxAsync(string schema)
    {
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"SELECT status, owner_id FROM {schema}.wolverine_incoming_envelopes WHERE message_type LIKE '%Ping' ORDER BY id",
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var rows = new List<(string, int)>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            rows.Add((reader.GetString(0), reader.GetInt32(1)));
        }

        return rows;
    }

    /// <summary>How many business messages a store's dead letter queue holds.</summary>
    public async Task<long> DeadLettersAsync(string schema)
    {
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"SELECT count(*) FROM {schema}.wolverine_dead_letters WHERE message_type LIKE '%Ping'", connection);
        return (long)(await command.ExecuteScalarAsync(CancellationToken.None))!;
    }

    /// <summary>The business messages' attempts in a store's inbox, oldest first.</summary>
    public async Task<IReadOnlyList<int>> AttemptsAsync(string schema)
    {
        await using var connection = new NpgsqlConnection(ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"SELECT attempts FROM {schema}.wolverine_incoming_envelopes WHERE message_type LIKE '%Ping' ORDER BY id",
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var attempts = new List<int>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            attempts.Add(reader.GetInt32(0));
        }

        return attempts;
    }
}

[CollectionDefinition(Name)]
public sealed class SpikeDatabaseCollection : ICollectionFixture<SpikeDatabase>
{
    public const string Name = "PostgreSQL 18";
}
