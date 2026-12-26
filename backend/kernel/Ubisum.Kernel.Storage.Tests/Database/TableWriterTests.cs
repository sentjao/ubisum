using Marten;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The table writer on PostgreSQL 18 (Kernel spec 5.1, 5.4): a declared table made by the store's schema, its rows
/// written in the unit of work's one commit, and a row another unit of work has changed since it was read.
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

    /// <summary>
    /// Of 1 to 7, 5 and 6 did not come; the next batch brings 5, 6, 8, 9, and the two ranges become one.
    /// </summary>
    [Fact]
    public async Task Two_rows_become_one_in_one_commit()
    {
        var (low, high) = await HoldTwoRangesAsync();

        var outcome = await CommitAsync(unitOfWork =>
        {
            Ranges.Update(unitOfWork, low, low with { LastSeq = 9 });
            Ranges.Delete(unitOfWork, high);
        });

        Assert.IsType<CommitOutcome.Committed>(outcome);
        Assert.Equal([low with { LastSeq = 9 }], await RangesOfAsync(low.DeviceId));
    }

    [Fact]
    public async Task The_writes_run_in_the_order_called()
    {
        var (low, high) = await HoldTwoRangesAsync();

        var outcome = await CommitAsync(unitOfWork =>
        {
            Ranges.Delete(unitOfWork, high);
            Ranges.Insert(unitOfWork, high with { LastSeq = 8 });
            Ranges.Update(unitOfWork, high with { LastSeq = 8 }, high with { FirstSeq = 6, LastSeq = 9 });
        });

        Assert.IsType<CommitOutcome.Committed>(outcome);
        Assert.Equal([low, high with { FirstSeq = 6, LastSeq = 9 }], await RangesOfAsync(low.DeviceId));
    }

    /// <summary>Both read the same row, and the second commits when the first already has.</summary>
    [Theory]
    [InlineData("update")]
    [InlineData("delete")]
    public async Task Of_two_that_read_the_same_row_the_second_is_a_conflict_and_writes_nothing(string second)
    {
        var (low, high) = await HoldTwoRangesAsync();
        await CommitAsync(unitOfWork => Ranges.Update(unitOfWork, high, high with { LastSeq = 9 }));

        var outcome = await CommitAsync(unitOfWork =>
        {
            Ranges.Insert(unitOfWork, low with { FirstSeq = 30, LastSeq = 30 });
            if (second == "update")
            {
                Ranges.Update(unitOfWork, high, high with { LastSeq = 10 });
            }
            else
            {
                Ranges.Delete(unitOfWork, high);
            }
        });

        var conflict = Assert.IsType<CommitOutcome.VersionConflict>(outcome);
        Assert.StartsWith(
            "A row of public.ranges is not as it was read",
            conflict.Exception.Message,
            StringComparison.Ordinal);
        Assert.Equal([low, high with { LastSeq = 9 }], await RangesOfAsync(low.DeviceId));
    }

    [Fact]
    public async Task An_insert_of_a_taken_key_is_refused_by_the_primary_key_even_beside_a_conflict()
    {
        var (low, high) = await HoldTwoRangesAsync();

        var outcome = await CommitAsync(unitOfWork =>
        {
            Ranges.Delete(unitOfWork, high with { LastSeq = 8 });
            Ranges.Insert(unitOfWork, low with { LastSeq = 5 });
        });

        var refused = Assert.IsType<CommitOutcome.Refused>(outcome);
        Assert.Equal(PostgresErrorCodes.UniqueViolation, refused.Server.SqlState);
        Assert.Equal("pkey_ranges", refused.Server.ConstraintName);
    }

    [Fact]
    public async Task A_row_of_every_type_is_written_as_it_is_and_found_again_as_read()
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
        var outcome = await CommitAsync(unitOfWork =>
        {
            EveryType.Update(unitOfWork, full, full with { Note = null, Tries = null });
            EveryType.Delete(unitOfWork, withNulls);
        });
        Assert.IsType<CommitOutcome.Committed>(outcome);
        Assert.Null(Assert.Single(await EveryTypeOfAsync(full.Id, withNulls.Id)).Tries);
    }

    /// <summary>A device of its own with the ranges 1..4 and 7..7.</summary>
    private async Task<(RangeRow Low, RangeRow High)> HoldTwoRangesAsync()
    {
        var low = new RangeRow(Guid.NewGuid(), 1, 4);
        var high = low with { FirstSeq = 7, LastSeq = 7 };
        await CommitAsync(unitOfWork =>
        {
            Ranges.Insert(unitOfWork, low);
            Ranges.Insert(unitOfWork, high);
        });
        return (low, high);
    }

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
