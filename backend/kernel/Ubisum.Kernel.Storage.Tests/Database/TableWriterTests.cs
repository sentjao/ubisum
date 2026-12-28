using Marten;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The table writer and the snapshot's reader on PostgreSQL 18 (Kernel spec 5.1, 5.3, 5.4): a declared table made by the
/// store's schema, its rows written in the unit of work's one commit and read in a snapshot, and a row another unit of
/// work has changed since it was read.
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

    private StateSnapshots<ITablesStore> Snapshots => _provider.GetRequiredService<StateSnapshots<ITablesStore>>();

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
        Assert.True(_provider.GetRequiredService<TableWriters<ITablesStore>>().IsTakenKey(refused));
    }

    [Fact]
    public async Task A_row_of_every_type_is_written_as_it_is_and_found_again_as_read()
    {
        var full = NewRowOfEveryType();
        var withNulls = full with { Id = Guid.NewGuid(), Ranges = [], Note = null, Tries = null };

        await CommitAsync(unitOfWork =>
        {
            EveryType.Insert(unitOfWork, full);
            EveryType.Insert(unitOfWork, withNulls);
        });

        Assert.Equivalent(full, Assert.Single(await EveryTypeOfAsync(full.Id)), strict: true);
        Assert.Equivalent(withNulls, Assert.Single(await EveryTypeOfAsync(withNulls.Id)), strict: true);
        var (readFull, readWithNulls) = (
            Assert.Single(await EveryTypeOfAsync(full.Id)),
            Assert.Single(await EveryTypeOfAsync(withNulls.Id)));
        var outcome = await CommitAsync(unitOfWork =>
        {
            EveryType.Update(unitOfWork, readFull, readFull with { Ranges = [1, 9], Note = null, Tries = null });
            EveryType.Delete(unitOfWork, readWithNulls);
        });
        Assert.IsType<CommitOutcome.Committed>(outcome);
        var changed = Assert.Single(await EveryTypeOfAsync(full.Id, withNulls.Id));
        Assert.Equal([1, 9], changed.Ranges);
        Assert.Null(changed.Tries);
    }

    /// <summary>The text written is not the text read back, yet the row is found by it.</summary>
    [Fact]
    public async Task A_json_is_kept_by_what_it_says_and_SQL_looks_into_it()
    {
        var row = NewRowOfEveryType() with { Json = """{"operation":"GNSS_FIX","kind":2}""" };
        await CommitAsync(unitOfWork => EveryType.Insert(unitOfWork, row));

        await using var snapshot = await Snapshots.OpenAsync(CancellationToken);
        var found = await snapshot.ReadAsync<JsonRow>(
            "select id, json from every_type where json->>'operation' = 'GNSS_FIX' and id = @id",
            new { id = row.Id },
            CancellationToken);
        Assert.Equal([new JsonRow(row.Id, """{"kind": 2, "operation": "GNSS_FIX"}""")], found);
        var outcome = await CommitAsync(unitOfWork => EveryType.Delete(unitOfWork, row));
        Assert.IsType<CommitOutcome.Committed>(outcome);
    }

    /// <summary>The stream is read first, then another unit of work changes the row the snapshot has not read yet.</summary>
    [Fact]
    public async Task The_rows_are_of_the_moment_the_stream_was_read()
    {
        var (low, high) = await HoldTwoRangesAsync();
        await using var snapshot = await Snapshots.OpenAsync(CancellationToken);
        await snapshot.LoadStreamAsync(low.DeviceId, CancellationToken);

        await CommitAsync(unitOfWork => Ranges.Update(unitOfWork, high, high with { LastSeq = 9 }));

        Assert.Equal([low, high], await RangesOfAsync(snapshot, low.DeviceId));
        Assert.Equal([low, high with { LastSeq = 9 }], await RangesOfAsync(low.DeviceId));
    }

    /// <summary>Dapper would leave a property without a column at its default and say nothing.</summary>
    [Fact]
    public async Task A_row_that_is_not_a_positional_record_is_refused()
    {
        await using var snapshot = await Snapshots.OpenAsync(CancellationToken);

        var refused = await Assert.ThrowsAsync<InvalidOperationException>(() =>
            snapshot.ReadAsync<RowOfProperties>("select 1 as other", new { }, CancellationToken));

        Assert.Contains("RowOfProperties has a parameterless constructor", refused.Message, StringComparison.Ordinal);
    }

    private static EveryTypeRow NewRowOfEveryType() =>
        new(
            Guid.NewGuid(),
            Flag: true,
            Count: -3,
            Seq: long.MaxValue,
            Latitude: 32.0853,
            Text: "ש",
            At: _at,
            Bytes: [0, 255],
            Ranges: [1, 4, 7, 7],
            Json: """{"kind": 16}""",
            Note: "a note",
            Tries: 4);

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

    private async Task<IReadOnlyList<RangeRow>> RangesOfAsync(Guid deviceId)
    {
        await using var snapshot = await Snapshots.OpenAsync(CancellationToken);
        return await RangesOfAsync(snapshot, deviceId);
    }

    private static Task<IReadOnlyList<RangeRow>> RangesOfAsync(ISnapshotReader reader, Guid deviceId) =>
        reader.ReadAsync<RangeRow>(
            """
            select device_id, first_seq, last_seq
            from ranges
            where device_id = @deviceId
            order by first_seq
            """,
            new { deviceId },
            CancellationToken);

    private async Task<IReadOnlyList<EveryTypeRow>> EveryTypeOfAsync(params Guid[] ids)
    {
        await using var snapshot = await Snapshots.OpenAsync(CancellationToken);
        return await snapshot.ReadAsync<EveryTypeRow>(
            """
            select id, flag, count, seq, latitude, "order" as text, at, bytes, ranges, json, note, tries
            from every_type
            where id = any(@ids)
            """,
            new { ids },
            CancellationToken);
    }

    private sealed record JsonRow(Guid Id, string Json);

    private sealed record RowOfProperties
    {
        public Guid Id { get; init; }
    }
}
