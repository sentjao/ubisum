using Marten;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;
using Weasel.Core;
using Weasel.Postgresql;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// One capability's migration session — at start and in post-lease step 0 (Kernel spec 11.1; rows 1.12b and 1.12c; the
/// author, 20.12): the DDL role's own unpooled connection, the migration lock held on it, and the generation re-read
/// under the lock. Opened, it reads the store's changes sorted and applies a script in one transaction of the Kernel's
/// own; disposed, it releases the lock and closes the connection. The caller owns what <see cref="OpenAsync"/> returns.
/// </summary>
internal sealed class MigrationSession : IAsyncDisposable
{
    private readonly LeasedCapability _capability;
    private readonly NpgsqlDataSource _dataSource;
    private readonly NpgsqlConnection _connection;
    private readonly MigrationLock _held;

    private MigrationSession(LeasedCapability capability, NpgsqlDataSource dataSource, NpgsqlConnection connection, MigrationLock held)
    {
        _capability = capability;
        _dataSource = dataSource;
        _connection = connection;
        _held = held;
    }

    /// <summary>
    /// The DDL connection opened, the migration lock taken (its wait as at start, 1.12b point 5a), the generation re-read
    /// under it; a failure leaves nothing open.
    /// </summary>
    /// <exception cref="StartRefusedException">A newer generation is current: this replica is stale and changes nothing.</exception>
    public static async Task<MigrationSession> OpenAsync(
        LeasedCapability capability,
        HostProcess process,
        IDatabaseCredentials credentials,
        ILogger log,
        TimeProvider time,
        CancellationToken cancellationToken)
    {
        var dataSource = DdlDataSource.Create(capability.Ddl, process.IdentityOn(capability.Name), credentials);
        NpgsqlConnection? connection = null;
        MigrationLock? held = null;
        try
        {
            connection = await dataSource.OpenConnectionAsync(cancellationToken);
            held = await MigrationLock.TakeAsync(connection, capability.Name, log, time, cancellationToken);
            await ThrowIfNewerGenerationAsync(connection, process.Generation, cancellationToken);
            return new MigrationSession(capability, dataSource, connection, held);
        }
        catch
        {
            await DisposeAsync(held, connection, dataSource);
            throw;
        }
    }

    /// <summary>The schemas of the capability's objects, read by <see cref="ReadChangesAsync"/>.</summary>
    public IReadOnlyList<string> Schemas { get; private set; } = [];

    /// <summary>Weasel's delta of the store's objects on this connection, sorted (<see cref="SchemaChangeSorting"/>).</summary>
    public async Task<IReadOnlyList<SchemaChange>> ReadChangesAsync(CancellationToken cancellationToken)
    {
        var objects = ObjectsOf(_capability.Store);
        var migrator = _capability.Store.Storage.Database.Migrator;
        var migration = await SchemaMigration.DetermineAsync(
            _connection,
            migrator,
            cancellationToken,
            SchemaExistenceCheck.WithSchemaCheck(objects));
        Schemas = [.. objects.SelectMany(schemaObject => schemaObject.AllNames()).Select(name => name.Schema)];
        return SchemaChangeSorting.Sort(migration.Deltas, migrator);
    }

    /// <summary>
    /// <paramref name="script"/> in one transaction: a failed statement rolls back every one before it (the disposal
    /// without a commit).
    /// </summary>
    /// <param name="script">The statements, in order (<see cref="MigrationScript"/>).</param>
    /// <param name="pass">The migration's pass, for the failure's message: <c>the start's migration</c>, <c>step 0</c>.</param>
    /// <param name="cancellationToken">The start, or the post-lease steps.</param>
    /// <exception cref="InvalidOperationException">A statement failed, the server's exception inner; nothing is applied.</exception>
    public async Task ApplyAsync(IReadOnlyList<MigrationStatement> script, string pass, CancellationToken cancellationToken)
    {
        await using var transaction = await _connection.BeginTransactionAsync(cancellationToken);
        foreach (var statement in script)
        {
            try
            {
                await using var command = new NpgsqlCommand(statement.Sql, _connection, transaction);
                await command.ExecuteNonQueryAsync(cancellationToken);
            }
            catch (PostgresException failed)
            {
                throw new InvalidOperationException(
                    $"{_capability.Name}: {pass} failed at {statement.What}; none of it is applied",
                    failed);
            }
        }

        await transaction.CommitAsync(cancellationToken);
    }

    /// <summary>The lock released, then the connection closed.</summary>
    public ValueTask DisposeAsync() => DisposeAsync(_held, _connection, _dataSource);

    private static async ValueTask DisposeAsync(MigrationLock? held, NpgsqlConnection? connection, NpgsqlDataSource dataSource)
    {
        if (held is not null)
        {
            await held.DisposeAsync();
        }

        if (connection is not null)
        {
            await connection.DisposeAsync();
        }

        await dataSource.DisposeAsync();
    }

    // Under the lock: a generation activated while this replica waited makes it stale; it changes nothing.
    private static async Task ThrowIfNewerGenerationAsync(
        NpgsqlConnection connection,
        OwnGeneration own,
        CancellationToken cancellationToken)
    {
        var current = await GenerationHistory.ReadCurrentOnAsync(connection, cancellationToken);
        if (Registration.FindNewerGeneration(own, current) is { } refusal)
        {
            throw new StartRefusedException(refusal);
        }
    }

    // The store's objects, post-processed with the whole array first, as Weasel's own migration does.
    private static ISchemaObject[] ObjectsOf(IDocumentStore store)
    {
        var objects = store.Storage.AllObjects().ToArray();
        foreach (var withPostProcessing in objects.OfType<ISchemaObjectWithPostProcessing>())
        {
            withPostProcessing.PostProcess(objects);
        }

        return objects;
    }
}
