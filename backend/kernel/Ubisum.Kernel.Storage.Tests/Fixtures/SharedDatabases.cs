using Marten;
using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Testing;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// A capability's database with its tables, made once for the tests of one class (its class fixture); they keep apart by
/// their own IDs.
/// </summary>
public abstract class SharedDatabase<TStore>(PostgreSqlServer server, Action<StoreOptions> tables) : IAsyncLifetime
    where TStore : class, ICapabilityStore
{
    public IConfigurationSection Section { get; } = server.Section();

    public ValueTask InitializeAsync() =>
        new(server.CreateCapabilityAsync<TStore>(tables));

    public ValueTask DisposeAsync() =>
        ValueTask.CompletedTask;
}

/// <summary>The processed table's, for <c>ProcessedMessagesTests</c>.</summary>
public sealed class ProcessedDatabase(PostgreSqlServer server)
    : SharedDatabase<IProcessedStore>(server, options => options.Schema.For<Note>());

/// <summary>The unit of work's, for <c>UnitOfWorkExecutorTests</c>.</summary>
public sealed class WorkDatabase(PostgreSqlServer server) : SharedDatabase<IWorkStore>(server, DeclareTables)
{
    private static void DeclareTables(StoreOptions options)
    {
        options.Schema.For<Note>();
        options.Events.AddEventType<NoteWritten>();
        options.Storage.ExtendedSchemaObjects.Add(KeysTable());
    }

    /// <summary>A table of the owner's own, written by SQL: the server's refusal comes as is.</summary>
    private static Table KeysTable()
    {
        var keys = new Table("work_keys");
        keys.AddColumn<string>("key").AsPrimaryKey();
        return keys;
    }
}
