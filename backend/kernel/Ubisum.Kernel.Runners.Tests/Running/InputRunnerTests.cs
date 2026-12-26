using System.Reflection;
using JasperFx;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>
/// What the kit leaves to the steps themselves (Kernel spec 4.3, 5.10, 8.2): the attempts, the budget, a new stream
/// beside the decision's own, the outcome line. On PostgreSQL 18.
/// </summary>
public sealed class InputRunnerTests : IAsyncDisposable
{
    private readonly ListLogger<InputRunner<ICounterStore>> _log = new();

    private readonly FakeTimeProvider _time = new();

    private readonly CounterDecider _decider = new();

    private readonly Guid _counter = Guid.NewGuid();

    private readonly ServiceProvider _services;

    public InputRunnerTests(CounterDatabase database) =>
        _services = database.Services(new ServiceCollection()
            .AddLogging()
            .AddSingleton<ILogger<InputRunner<ICounterStore>>>(_log)
            .AddSingleton<TimeProvider>(_time));

    private InputRunner<ICounterStore> Runner => _services.GetRequiredService<InputRunner<ICounterStore>>();

    private OutsideWriter<ICounterStore> Outside => new(_services);

    public ValueTask DisposeAsync() => _services.DisposeAsync();

    [Fact]
    public async Task A_conflict_in_every_attempt_ends_as_transient_after_the_third()
    {
        _decider.Deciding = _ => Outside.Move(_counter, 1);

        var failure = await Assert.ThrowsAsync<TransientHandlingException>(
            () => Runner.FactAsync(_decider, _counter, Inputs.Fact(10)));

        Assert.IsAssignableFrom<ConcurrencyException>(failure.InnerException);
        Assert.Equal([0, 1, 2], _decider.Calls.Select(call => call.State));
        Assert.Equal([1, 1, 1], await Outside.MovesAsync(_counter, TestContext.Current.CancellationToken));
        var line = Assert.Single(_log.Lines);
        Assert.Equal((LogLevel.Warning, 4400), (line.Level, line.EventId));
        Assert.Same(failure, line.Exception);
    }

    [Fact]
    public async Task A_budget_spent_before_the_commit_ends_as_transient_and_writes_nothing()
    {
        var input = Inputs.Fact(10);
        _decider.Deciding = _ => _time.Advance(InputRunner<ICounterStore>.HandlingBudget);

        var failure = await Assert.ThrowsAsync<TransientHandlingException>(
            () => Runner.FactAsync(_decider, _counter, input));

        Assert.IsAssignableFrom<OperationCanceledException>(failure.InnerException);
        Assert.Empty(await Outside.MovesAsync(_counter, TestContext.Current.CancellationToken));
        Assert.Null(await Outside.ProcessedAsync(input, TestContext.Current.CancellationToken));
    }

    [Fact]
    public async Task The_budget_is_one_for_all_the_attempts()
    {
        _decider.Deciding = call =>
        {
            _time.Advance(InputRunner<ICounterStore>.HandlingBudget / 2);
            if (call == 1)
            {
                Outside.Move(_counter, 1);
            }
        };

        await Assert.ThrowsAsync<TransientHandlingException>(() => Runner.FactAsync(_decider, _counter, Inputs.Fact(10)));

        Assert.Equal(2, _decider.Calls.Count);
        Assert.Equal([1], await Outside.MovesAsync(_counter, TestContext.Current.CancellationToken));
    }

    [Fact]
    public async Task A_new_stream_is_written_with_the_decision_s_own_in_one_commit()
    {
        var splitter = new SplittingDecider();

        await Runner.FactAsync(splitter, _counter, Inputs.Fact(10));
        await Runner.FactAsync(splitter, _counter, Inputs.Fact(4));

        var moves = await Task.WhenAll(splitter.Started.Select(
            id => Outside.MovesAsync(id, TestContext.Current.CancellationToken)));
        Assert.Equal([10, 4], await Outside.MovesAsync(_counter, TestContext.Current.CancellationToken));
        Assert.Equal([[-10], [-4]], moves);
    }

    [Fact]
    public async Task A_bug_in_the_decider_passes_unchanged()
    {
        var bug = new InvalidOperationException("a bug in the decision");
        _decider.Deciding = _ => throw bug;

        var thrown = await Assert.ThrowsAsync<InvalidOperationException>(
            () => Runner.FactAsync(_decider, _counter, Inputs.Fact(10)));

        Assert.Same(bug, thrown);
    }

    [Fact]
    public async Task One_outcome_line_per_input()
    {
        var input = Inputs.Fact(10);

        await Runner.FactAsync(_decider, _counter, input);
        await Runner.FactAsync(_decider, _counter, input);

        Assert.Equal(2, _log.Lines.Count);
        Assert.Contains($"counter-one handled {typeof(Counted).FullName} {input.Id}: Accepted", _log.Lines[0].Text, StringComparison.Ordinal);
        Assert.Contains(": Duplicate", _log.Lines[1].Text, StringComparison.Ordinal);
    }

    [Fact]
    public async Task A_reused_key_is_answered_and_its_outcome_line_is_a_warning()
    {
        var input = Inputs.Fact(10);
        await Runner.FactAsync(_decider, _counter, input);
        var reused = new Message<RaiseCounter>(
            input.Id, input.CorrelationId, input.CausationId, input.ReceivedAt, input.Actor, new RaiseCounter(20));

        var result = await Runner.CommandAsync(_decider, _counter, reused);

        Assert.Equal(new HandlingResult.KeyReused(typeof(Counted).FullName!), result);
        var line = _log.Lines[^1];
        Assert.Equal((LogLevel.Warning, 4401), (line.Level, line.EventId));
        Assert.Null(line.Exception);
        Assert.Contains(typeof(Counted).FullName!, line.Text, StringComparison.Ordinal);
    }

    [Fact]
    public void The_entries_take_no_cancellation_token()
    {
        var withToken = typeof(InputRunner<>)
            .GetMethods(BindingFlags.Public | BindingFlags.Instance | BindingFlags.DeclaredOnly)
            .Where(method => method.GetParameters().Any(p => p.ParameterType == typeof(CancellationToken)))
            .Select(method => method.Name);

        Assert.True(
            !withToken.Any(),
            "InputRunner's entries take no CancellationToken: a received input is handled to its end though its sender "
            + "has left, and the only token is the budget's, made inside (Kernel spec 4.3; 4.11, rule 14).");
    }

    /// <summary>Writes the input to its own stream and its opposite to a new one.</summary>
    private sealed class SplittingDecider : IDecider<int, CounterMoved>
    {
        public List<Guid> Started { get; } = [];

        public int Initial => 0;

        public Decision<CounterMoved> Decide(int state, Message input, DecisionContext context)
        {
            var by = ((Message<Counted>)input).Body.By;
            var started = context.NewStreamId();
            Started.Add(started);
            return Decision<CounterMoved>.Accept()
                .Append(context.StreamId, new CounterMoved(by))
                .Append(started, new CounterMoved(-by));
        }

        public int Evolve(int state, CounterMoved e) => state + e.By;
    }
}
