using Marten;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The table writer on PostgreSQL 18 (Kernel spec 5.1, 5.4): a declared table made by the store's schema, its rows
/// inserted and deleted in the unit of work's one commit, the primary key deciding between two units of work.
/// </summary>
public sealed class TableWriterTests : IClassFixture<TablesDatabase>, IAsyncDisposable
{
    private static readonly DateTimeOffset _at = new(2026, 12, 26, 14, 0, 0, 250, TimeSpan.Zero);

    private readonly ServiceProvider _provider;

    public TableWriterTests(TablesDatabase database) =>
        _provider = new ServiceCollection()
            .AddLogging()
            .AddCapabilityStore<ITablesStore>(database.Section, TablesDatabase.DeclareStorage)
            .BuildServiceProvider();

    private static CancellationToken CancellationToken => TestContext.Current.CancellationToken;

    private ITableWriter<RangeRow> Ranges => _provider.GetRequiredService<ITableWriter<RangeRow>>();

    private ITableWriter<EveryTypeRow> EveryType => _provider.GetRequiredService<ITableWriter<EveryTypeRow>>();

    public ValueTask DisposeAsync() => _provider.DisposeAsync();

    /// <summary>Otherwise every start's migration would alter the table again.</summary>
    [Fact]
    public Task The_table_made_is_the_table_declared() =>
        _provider.GetRequiredService<ITablesStore>()
            .Storage
            .Database
            .AssertDatabaseMatchesConfigurationAsync(CancellationToken);

    [Fact]
    public async Task A_row_is_changed_by_its_delete_and_insert_in_one_commit()
    {
        var held = new RangeRow(Guid.NewGuid(), 1, 5);
        var other = held with { FirstSeq = 9, LastSeq = 9 };
        await CommitAsync(unitOfWork =>
        {
            Ranges.Insert(unitOfWork, held);
            Ranges.Insert(unitOfWork, other);
        });

        var outcome = await CommitAsync(Change(held, lastSeq: 7));

        Assert.IsType<CommitOutcome.Committed>(outcome);
        Assert.Equal([held with { LastSeq = 7 }, other], await RangesOfAsync(held.DeviceId));
    }

    /// <summary>
    /// Both read 1..5, and the second commits when the first already has: it must not replace the first one's row.
    /// </summary>
    [Fact]
    public async Task Of_two_that_read_the_same_row_the_second_is_refused_and_writes_nothing()
    {
        var read = new RangeRow(Guid.NewGuid(), 1, 5);
        await CommitAsync(unitOfWork => Ranges.Insert(unitOfWork, read));
        await CommitAsync(Change(read, lastSeq: 7));

        var outcome = await CommitAsync(Change(read, lastSeq: 6));

        var refused = Assert.IsType<CommitOutcome.Refused>(outcome);
        Assert.Equal(PostgresErrorCodes.UniqueViolation, refused.Server.SqlState);
        Assert.Equal("pkey_ranges", refused.Server.ConstraintName);
        Assert.Equal([read with { LastSeq = 7 }], await RangesOfAsync(read.DeviceId));
    }

    [Fact]
    public async Task A_row_of_every_type_is_written_as_it_is_and_found_again_by_its_delete()
    {
        var full = new EveryTypeRow(
            Guid.NewGuid(),
            Flag: true,
            Count: -3,
            Seq: long.MaxValue,
            Latitude: 32.0853,
            Text: "ש",
            At: _at,
            Bytes: [0, 255],
            Note: "a note",
            Tries: 4);
        var withNulls = full with { Id = Guid.NewGuid(), Note = null, Tries = null };

        await CommitAsync(unitOfWork =>
        {
            EveryType.Insert(unitOfWork, full);
            EveryType.Insert(unitOfWork, withNulls);
        });

        Assert.Equivalent(full, Assert.Single(await EveryTypeOfAsync(full.Id)), strict: true);
        Assert.Equivalent(withNulls, Assert.Single(await EveryTypeOfAsync(withNulls.Id)), strict: true);
        await CommitAsync(unitOfWork =>
        {
            EveryType.Delete(unitOfWork, full);
            EveryType.Delete(unitOfWork, withNulls);
        });
        Assert.Empty(await EveryTypeOfAsync(full.Id, withNulls.Id));
    }

    private Action<UnitOfWork> Change(RangeRow held, long lastSeq) =>
        unitOfWork =>
        {
            Ranges.Delete(unitOfWork, held);
            Ranges.Insert(unitOfWork, held with { LastSeq = lastSeq });
        };

    private Task<CommitOutcome> CommitAsync(Action<UnitOfWork> work) =>
        _provider.GetRequiredService<UnitOfWorkExecutor<ITablesStore>>().ExecuteAsync(
            "table-writer-tests",
            "a table",
            (unitOfWork, _) =>
            {
                work(unitOfWork);
                return Task.CompletedTask;
            },
            CancellationToken);

    private Task<List<RangeRow>> RangesOfAsync(Guid deviceId) =>
        ReadAsync(
            "select * from ranges where device_id = any(@ids) order by first_seq",
            [deviceId],
            reader => new RangeRow(reader.GetGuid(0), reader.GetInt64(1), reader.GetInt64(2)));

    private Task<List<EveryTypeRow>> EveryTypeOfAsync(params Guid[] ids) =>
        ReadAsync("select * from every_type where id = any(@ids)", ids, EveryTypeRowOf);

    private static EveryTypeRow EveryTypeRowOf(NpgsqlDataReader reader) =>
        new(
            reader.GetGuid(0),
            reader.GetBoolean(1),
            reader.GetInt32(2),
            reader.GetInt64(3),
            reader.GetDouble(4),
            reader.GetString(5),
            reader.GetFieldValue<DateTimeOffset>(6),
            reader.GetFieldValue<byte[]>(7),
            reader.IsDBNull(8) ? null : reader.GetString(8),
            reader.IsDBNull(9) ? null : reader.GetInt32(9));

    private async Task<List<TRow>> ReadAsync<TRow>(string sql, Guid[] ids, Func<NpgsqlDataReader, TRow> rowOf)
    {
        var dataSource = _provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(ITablesStore)).Pooled;
        await using var command = dataSource.CreateCommand(sql);
        command.Parameters.AddWithValue("ids", ids);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken);
        var rows = new List<TRow>();
        while (await reader.ReadAsync(CancellationToken))
        {
            rows.Add(rowOf(reader));
        }

        return rows;
    }
}
