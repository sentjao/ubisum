using Microsoft.Extensions.DependencyInjection;
using Npgsql;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>
/// A decision's row changes (Kernel spec 4.3 step 6, 4.9): written in the one commit with its events and its processed
/// <c>Id</c>, or not at all. On PostgreSQL 18.
/// </summary>
public sealed class InputRunnerRowsTests(CounterDatabase database) : IAsyncDisposable
{
    private readonly Guid _counter = Guid.NewGuid();

    private readonly ServiceProvider _services = database.Services(new ServiceCollection().AddLogging());

    private static CancellationToken CancellationToken => TestContext.Current.CancellationToken;

    private OutsideWriter<ICounterStore> Outside => new(_services);

    private NpgsqlDataSource DataSource =>
        _services.GetRequiredKeyedService<CapabilityDataSources>(typeof(ICounterStore)).Pooled;

    public ValueTask DisposeAsync() => _services.DisposeAsync();

    [Fact]
    public async Task Rows_of_two_tables_are_written_with_the_events()
    {
        var tally = new Tally(_counter, 10);
        var note = new Note(_counter, "opened");

        await HandleAsync(accept => accept.Append(_counter, new CounterMoved(10)).Insert(tally).Insert(note));
        await HandleAsync(accept => accept.Update(tally, tally with { Total = 14 }));

        Assert.Equal([10], await Outside.MovesAsync(_counter, CancellationToken));
        Assert.Equal(14, await TotalAsync());
        Assert.Equal("opened", await ValueAsync("select text from notes where counter_id = $1"));
    }

    [Fact]
    public async Task A_row_changed_since_it_was_read_is_decided_again_and_the_first_attempt_leaves_nothing()
    {
        var stale = new Tally(_counter, 1);
        var held = stale with { Total = 5 };
        await HandleAsync(accept => accept.Insert(held));
        var input = Inputs.Fact(10);

        var result = await HandleAsync(
            input,
            accept => accept.Append(_counter, new CounterMoved(11)).Update(stale, stale with { Total = 11 }),
            accept => accept.Append(_counter, new CounterMoved(15)).Update(held, held with { Total = 15 }));

        Assert.Equal(new HandlingResult.Done(), result);
        Assert.Equal([15], await Outside.MovesAsync(_counter, CancellationToken));
        Assert.Equal(15, await TotalAsync());
        Assert.NotNull(await Outside.ProcessedAsync(input, CancellationToken));
    }

    /// <summary>
    /// A decider without loaded rows knows of the row by its stream alone. Another input moves the stream and inserts
    /// the row; the commit is then refused by the row's key, before Marten compares the stream's version.
    /// </summary>
    [Fact]
    public async Task A_row_inserted_since_the_stream_was_loaded_is_decided_again()
    {
        var others = new Tally(_counter, 7);

        var result = await HandleAsync(
            Inputs.Fact(10),
            accept =>
            {
                Outside.Move(_counter, 7);
                InsertOutside(others);
                return accept.Insert(new Tally(_counter, 10));
            },
            accept => accept.Update(others, others with { Total = 17 }));

        Assert.Equal(new HandlingResult.Done(), result);
        Assert.Equal(17, await TotalAsync());
    }

    /// <summary>The repeat inserts the same row, whose key is taken too: the processed <c>Id</c> must be met first.</summary>
    [Fact]
    public async Task A_repeat_of_a_fact_that_inserted_a_row_is_already_done()
    {
        var input = Inputs.Fact(10);
        await HandleAsync(input, accept => accept.Insert(new Tally(_counter, 10)));

        var repeated = await HandleAsync(input, accept => accept.Insert(new Tally(_counter, 10)));

        Assert.Equal(new HandlingResult.AlreadyDone(), repeated);
    }

    [Fact]
    public async Task A_row_without_a_table_is_a_bug_and_nothing_is_written()
    {
        var input = Inputs.Fact(10);

        var bug = await Assert.ThrowsAsync<InvalidOperationException>(() => HandleAsync(
            input,
            accept => accept.Append(_counter, new CounterMoved(10)).Insert(new Undeclared(_counter))));

        Assert.Contains("Table<Undeclared>", bug.Message, StringComparison.Ordinal);
        Assert.Empty(await Outside.MovesAsync(_counter, CancellationToken));
        Assert.Null(await Outside.ProcessedAsync(input, CancellationToken));
    }

    private Task<HandlingResult> HandleAsync(Func<Accepted<CounterMoved>, Accepted<CounterMoved>> decision) =>
        HandleAsync(Inputs.Fact(10), decision);

    /// <param name="input">The fact.</param>
    /// <param name="attempts">What each attempt decides, in order.</param>
    private Task<HandlingResult> HandleAsync(
        Message<Counted> input,
        params Func<Accepted<CounterMoved>, Accepted<CounterMoved>>[] attempts) =>
        _services
            .GetRequiredService<InputRunner<ICounterStore>>()
            .FactAsync(new GivenDecisions(attempts), _counter, input);

    /// <summary>Another process's row. Synchronous, for a decision is.</summary>
    private void InsertOutside(Tally row)
    {
        using var command = DataSource.CreateCommand("insert into tallies (counter_id, total) values ($1, $2)");
        command.Parameters.Add(new() { Value = row.CounterId });
        command.Parameters.Add(new() { Value = row.Total });
        command.ExecuteNonQuery();
    }

    private async Task<long> TotalAsync() =>
        (long)(await ValueAsync("select total from tallies where counter_id = $1"))!;

    private async Task<object?> ValueAsync(string sql)
    {
        await using var command = DataSource.CreateCommand(sql);
        command.Parameters.Add(new() { Value = _counter });
        return await command.ExecuteScalarAsync(CancellationToken);
    }

    /// <summary>A row type the storage map does not declare.</summary>
    private sealed record Undeclared(Guid Id);

    /// <summary>Decides what the test gave it, one decision per attempt; one more attempt is an error.</summary>
    private sealed class GivenDecisions(
        IEnumerable<Func<Accepted<CounterMoved>, Accepted<CounterMoved>>> attempts) : IDecider<int, CounterMoved>
    {
        private readonly Queue<Func<Accepted<CounterMoved>, Accepted<CounterMoved>>> _attempts = new(attempts);

        public int Initial => 0;

        public Decision<CounterMoved> Decide(int state, Message input, DecisionContext context)
        {
            var decide = _attempts.Dequeue();
            return decide(Decision<CounterMoved>.Accept());
        }

        public int Evolve(int state, CounterMoved e) => state + e.By;
    }
}
