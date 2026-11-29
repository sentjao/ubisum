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
