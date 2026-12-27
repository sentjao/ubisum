using Marten;
using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Testing;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// A capability's database with its tables, made once for the tests of one class (its class fixture); they keep apart by
/// their own IDs.
/// </summary>
public abstract class SharedDatabase<TStore>(
    PostgreSqlServer server,
    Action<StoreOptions> tables,
    Action<StorageMap>? storage = null) : IAsyncLifetime
    where TStore : class, ICapabilityStore
{
    public IConfigurationSection Section { get; } = server.Section();

    public ValueTask InitializeAsync() =>
        new(server.CreateCapabilityAsync<TStore>(tables, storage));

    public ValueTask DisposeAsync() =>
        ValueTask.CompletedTask;
}

/// <summary>The processed table's, for <c>ProcessedMessagesTests</c>.</summary>
public sealed class ProcessedDatabase(PostgreSqlServer server)
    : SharedDatabase<IProcessedStore>(server, options => options.Schema.For<Note>());

/// <summary>
/// The table writer's and the snapshot reader's, for <c>TableWriterTests</c>: its tables and queries are the storage
/// map's, and its event tables are for the stream read beside the rows.
/// </summary>
public sealed class TablesDatabase(PostgreSqlServer server)
    : SharedDatabase<ITablesStore>(server, options => options.Events.AddEventType<NoteWritten>(), DeclareStorage)
{
    public static void DeclareStorage(StorageMap map)
    {
        map.Table<RangeRow>("ranges", t => t
            .KeyColumn("device_id", row => row.DeviceId)
            .KeyColumn("first_seq", row => row.FirstSeq)
            .Column("last_seq", row => row.LastSeq));
        map.Table<EveryTypeRow>("every_type", t => t
            .KeyColumn("id", row => row.Id)
            .Column("flag", row => row.Flag)
            .Column("count", row => row.Count)
            .Column("seq", row => row.Seq)
            .Column("latitude", row => row.Latitude)
            .Column("order", row => row.Text)          // a reserved word, on purpose
            .Column("at", row => row.At)
            .Column("bytes", row => row.Bytes)
            .Column("ranges", row => row.Ranges)
            .NullableColumn("note", row => row.Note)
            .NullableColumn("tries", row => row.Tries));
        map.Query<RangeRow>(
            "by-device",
            "select device_id, first_seq, last_seq from ranges where device_id = @deviceId order by first_seq");
        map.Query<EveryTypeRow>(
            "by-ids",
            """
            select id, flag, count, seq, latitude, "order" as text, at, bytes, ranges, note, tries
            from every_type
            where id = any(@ids)
            """);
    }
}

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
