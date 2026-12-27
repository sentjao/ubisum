using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>
/// A decision made on table rows (Kernel spec 4.1, 4.3 step 1, 4.10): loaded in the stream's snapshot, on every attempt.
/// As in every device batch of slice 1, the decision appends nothing and its stream does not exist. On PostgreSQL 18.
/// </summary>
public sealed class InputRunnerLoadedRowsTests : IAsyncDisposable
{
    private readonly Guid _counter = Guid.NewGuid();

    private readonly TallyDecider _decider = new();

    private readonly TallyLoader _loader;

    private readonly ServiceProvider _services;

    public InputRunnerLoadedRowsTests(CounterDatabase database)
    {
        _loader = new TallyLoader(_counter);
        _services = database.Services(new ServiceCollection().AddLogging());
    }

    private static CancellationToken CancellationToken => TestContext.Current.CancellationToken;

    private OutsideWriter<ICounterStore> Outside => new(_services);

    public ValueTask DisposeAsync() =>
        _services.DisposeAsync();

    [Fact]
    public async Task Each_input_is_decided_on_the_row_the_one_before_it_left_and_no_stream_appears()
    {
        var second = Inputs.Fact(4);

        var results = new[]
        {
            await HandleAsync(Inputs.Fact(10)),
            await HandleAsync(second),
            await HandleAsync(second),
        };

        Assert.Equal(
            [new HandlingResult.Done(), new HandlingResult.Done(), new HandlingResult.AlreadyDone()],
            results);
        Assert.Equal([null, 10, 14], _decider.Totals);
        Assert.Equal(14, await TotalAsync());
        Assert.Equal(0L, await ValueAsync("select count(*) from mt_streams where id = $1"));
    }

    /// <summary>Two inputs of a new counter at once: both find no row, and the second's insert meets the first's key.</summary>
    [Fact]
    public async Task A_row_inserted_since_the_load_is_loaded_and_the_input_decided_again()
    {
        var input = Inputs.Fact(10);
        _loader.AfterFirstRead = () => HandleOtherAsync(4);

        var result = await HandleAsync(input);

        Assert.Equal(new HandlingResult.Done(), result);
        Assert.Equal([null, 4], _decider.Totals);
        Assert.Equal(14, await TotalAsync());
        Assert.NotNull(await Outside.ProcessedAsync(input, CancellationToken));
    }

    [Fact]
    public async Task A_row_updated_since_the_load_is_loaded_and_the_input_decided_again()
    {
        await HandleOtherAsync(1);
        _loader.AfterFirstRead = () => HandleOtherAsync(4);

        var result = await HandleAsync(Inputs.Fact(10));

        Assert.Equal(new HandlingResult.Done(), result);
        Assert.Equal([1, 5], _decider.Totals);
        Assert.Equal(15, await TotalAsync());
    }

    /// <summary>
    /// The stream is loaded, then another input changes both it and the row: the rows read after that are still of the
    /// stream's moment, and the next attempt sees both changes.
    /// </summary>
    [Fact]
    public async Task The_rows_and_the_stream_are_of_one_moment()
    {
        _loader.BeforeFirstRead = async () =>
        {
            Outside.Move(_counter, 7);
            await HandleOtherAsync(4);
        };

        await HandleAsync(Inputs.Fact(10));

        Assert.Equal([(0, null), (7, 4)], _decider.Calls);
        Assert.Equal(14, await TotalAsync());
    }

    private Task<HandlingResult> HandleAsync(Message<Counted> input) =>
        HandleAsync(input, _decider, _loader);

    /// <summary>Another process's input, handled from its load to its commit.</summary>
    private Task HandleOtherAsync(int by) =>
        HandleAsync(Inputs.Fact(by), new TallyDecider(), new TallyLoader(_counter));

    private Task<HandlingResult> HandleAsync(
        Message<Counted> input,
        TallyDecider decider,
        TallyLoader loader) =>
        _services
            .GetRequiredService<InputRunner<ICounterStore>>()
            .FactAsync(decider, loader, _counter, input);

    private async Task<long> TotalAsync() =>
        (long)(await ValueAsync("select total from tallies where counter_id = $1"))!;

    private async Task<object?> ValueAsync(string sql)
    {
        var dataSource = _services.GetRequiredKeyedService<CapabilityDataSources>(typeof(ICounterStore)).Pooled;
        await using var command = dataSource.CreateCommand(sql);
        command.Parameters.Add(new() { Value = _counter });
        return await command.ExecuteScalarAsync(CancellationToken);
    }

    /// <summary>Adds the input to the counter's row, inserting it if there is none. It notes what it was given.</summary>
    private sealed class TallyDecider : IRowsDecider<int, Tally?, CounterMoved>
    {
        public List<(int State, long? Total)> Calls { get; } = [];

        public IEnumerable<long?> Totals => Calls.Select(call => call.Total);

        public int Initial => 0;

        public Decision<CounterMoved> Decide(int state, Message input, DecisionContext<Tally?> context)
        {
            var held = context.Rows;
            Calls.Add((state, held?.Total));
            var by = ((Message<Counted>)input).Body.By;
            var decision = Decision<CounterMoved>.Accept();
            return held is null
                ? decision.Insert(new Tally(context.StreamId, by))
                : decision.Update(held, held with { Total = held.Total + by });
        }

        public int Evolve(int state, CounterMoved e) =>
            state + e.By;
    }

    /// <summary>Loads the counter's row, or null; a test acts around its first read.</summary>
    private sealed class TallyLoader(Guid counterId) : IRowsLoader<Counted, Tally?>
    {
        public Func<Task>? BeforeFirstRead { get; set; }

        public Func<Task>? AfterFirstRead { get; set; }

        public async Task<Tally?> LoadAsync(
            ISnapshotReader reader,
            Message<Counted> input,
            CancellationToken cancellationToken)
        {
            var (before, after) = (BeforeFirstRead, AfterFirstRead);
            (BeforeFirstRead, AfterFirstRead) = (null, null);
            await (before?.Invoke() ?? Task.CompletedTask);
            var rows = await reader.ReadAsync<Tally>(
                "select counter_id, total from tallies where counter_id = @counterId",
                new { counterId },
                cancellationToken);
            await (after?.Invoke() ?? Task.CompletedTask);
            return rows.SingleOrDefault();
        }
    }
}
