using Marten;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;
using Weasel.Core;
using Weasel.Postgresql;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The start's migration of one capability (Kernel spec 11.1 items 1–4; plan row 1.12b; the author, 20.12), right after
/// its generation's registration: on the DDL connection, under the migration lock, the generation re-read, then Weasel's
/// delta of the store's objects sorted (<see cref="SchemaChangeSorting"/>) and its expanding part applied in one
/// transaction of the Kernel's own, after the runtime role's default privileges. A refused change refuses the start
/// before anything is written; a failed statement rolls back the whole transaction and fails the start. Marten's own
/// apply is not used: it runs on the runtime role's data source, applies drops, and opens no transaction.
/// </summary>
/// <param name="process">The process: its generation, re-read against, and its identity on the DDL connection.</param>
/// <param name="credentials">The DDL identity's Entra credential: its token taken at each opening.</param>
/// <param name="log">The host's lines, each naming its capability.</param>
/// <param name="time">The lock's pauses (Kernel spec 3.1).</param>
internal sealed class StartMigration(
    HostProcess process,
    IDatabaseCredentials credentials,
    ILogger log,
    TimeProvider time)
{
    /// <summary>The capability's database migrated, or the start refused or failed; nothing is left open.</summary>
    /// <exception cref="StartRefusedException">A newer generation is current, or a change refuses the start.</exception>
    /// <exception cref="InvalidOperationException">A statement failed; the transaction is rolled back.</exception>
    public async Task RunAsync(LeasedCapability capability, CancellationToken cancellationToken)
    {
        await using var dataSource = DdlDataSource.Create(capability.Ddl, process.IdentityOn(capability.Name), credentials);
        await using var connection = await dataSource.OpenConnectionAsync(cancellationToken);
        await using var held = await MigrationLock.TakeAsync(connection, capability.Name, log, time, cancellationToken);
        await ThrowIfNewerGenerationAsync(connection, cancellationToken);
        await MigrateAsync(connection, capability, cancellationToken);
    }

    // Under the lock: a generation activated while this start waited makes this replica stale; it changes nothing.
    private async Task ThrowIfNewerGenerationAsync(NpgsqlConnection connection, CancellationToken cancellationToken)
    {
        var current = await GenerationHistory.ReadCurrentOnAsync(connection, cancellationToken);
        if (Registration.FindNewerGeneration(process.Generation, current) is { } refusal)
        {
            throw new StartRefusedException(refusal);
        }
    }

    private async Task MigrateAsync(NpgsqlConnection connection, LeasedCapability capability, CancellationToken cancellationToken)
    {
        var objects = ObjectsOf(capability.Store);
        var migrator = capability.Store.Storage.Database.Migrator;
        var migration = await SchemaMigration.DetermineAsync(
            connection,
            migrator,
            cancellationToken,
            SchemaExistenceCheck.WithSchemaCheck(objects));
        var changes = SchemaChangeSorting.Sort(migration.Deltas, migrator);
        LogTheOthers(capability.Name, changes);
        ThrowIfRefused(changes);

        var atStart = changes.Where(change => change.Kind == SchemaChangeKind.AtStart).ToList();
        var script = MigrationScript.Of(capability.Database.RuntimeRole, SchemasOf(objects), atStart);
        await ApplyAsync(connection, capability.Name, script, cancellationToken);
        LogTheResult(capability.Name, atStart);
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

    private static IEnumerable<string> SchemasOf(IEnumerable<ISchemaObject> objects) =>
        objects.SelectMany(schemaObject => schemaObject.AllNames()).Select(name => name.Schema);

    private static void ThrowIfRefused(IReadOnlyList<SchemaChange> changes)
    {
        var refused = changes.Where(change => change.Kind == SchemaChangeKind.RefusesTheStart).ToList();
        if (refused.Count > 0)
        {
            throw new StartRefusedException(
                $"the model cannot be applied without a manual step (Kernel spec 11.1): {string.Join("; ", refused)}");
        }
    }

    // One transaction: a failed statement rolls back every one before it (the disposal without a commit).
    private static async Task ApplyAsync(
        NpgsqlConnection connection,
        string capability,
        IReadOnlyList<MigrationStatement> script,
        CancellationToken cancellationToken)
    {
        await using var transaction = await connection.BeginTransactionAsync(cancellationToken);
        foreach (var statement in script)
        {
            try
            {
                await using var command = new NpgsqlCommand(statement.Sql, connection, transaction);
                await command.ExecuteNonQueryAsync(cancellationToken);
            }
            catch (PostgresException failed)
            {
                throw new InvalidOperationException(
                    $"{capability}: the start's migration failed at {statement.What}; none of it is applied",
                    failed);
            }
        }

        await transaction.CommitAsync(cancellationToken);
    }

    private void LogTheOthers(string capability, IEnumerable<SchemaChange> changes)
    {
        foreach (var change in changes)
        {
            switch (change.Kind)
            {
                case SchemaChangeKind.AtStepZero:
                    log.ChangeLeftForStepZeroInfo(capability, change.Object, change.What);
                    break;
                case SchemaChangeKind.SkippedChange:
                    log.ChangeSkippedWarning(capability, change.Object, change.What);
                    break;
                case SchemaChangeKind.SkippedOther:
                    log.DifferenceSkippedInfo(capability, change.Object, change.What);
                    break;
            }
        }
    }

    private void LogTheResult(string capability, IReadOnlyList<SchemaChange> applied)
    {
        foreach (var change in applied)
        {
            log.ChangeAppliedDebug(capability, change.Object, change.What);
        }

        if (applied.Count > 0)
        {
            log.MigratedInfo(capability, applied.Count);
        }
        else
        {
            log.NoChangesInfo(capability);
        }
    }
}
