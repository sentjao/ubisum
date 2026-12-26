using Marten;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// The runner's guarantees (Kernel spec 4.4; HLD 7.8), one kit for every runner and every service: a test project
/// derives from it, gives its configured services and hands each input to its own runner. Needs a real PostgreSQL. This
/// first version holds what slice 1 uses: guarantees 1, 2, 3 and 6; the outbox and the timers come with slice 2.
/// </summary>
/// <typeparam name="TStore">The store's marker of the capability the kit runs in.</typeparam>
public abstract class GuaranteeTests<TStore>
    where TStore : class, ICapabilityStore
{
    private static readonly Guid _personId = new("9e8d7c6b-5a49-4b38-a271-6f5e4d3c2b1a");

    private static readonly DateTimeOffset _receivedAt = new(2026, 12, 22, 10, 15, 30, 250, TimeSpan.Zero);

    /// <summary>The kit's convention: an input received at this time fails at its commit.</summary>
    private static readonly DateTimeOffset _faultyReceipt = new(1999, 12, 31, 0, 0, 0, TimeSpan.Zero);

    /// <summary>The kit's events in the capability's store: called where the store is configured.</summary>
    public static void DeclareCounterIn(StoreOptions options)
    {
        ArgumentNullException.ThrowIfNull(options);
        options.Events.AddEventType<CounterMoved>();
    }

    /// <summary>
    /// The kit's fault in the capability's database: called once, where the store's tables have been made. From then on
    /// the server refuses the processed row of an input received at <see cref="_faultyReceipt"/>, in the middle of its
    /// commit's batch, the events beside it; any other input passes.
    /// </summary>
    public static Task AddCommitFaultAsync(TestDatabase database)
    {
        ArgumentNullException.ThrowIfNull(database);
        return database.ExecuteAsDdlRoleAsync(
            $"""
             create function fail_the_commit() returns trigger language plpgsql as
             $$ begin raise exception 'a fault injected at the commit' using errcode = '23514'; end $$;
             create trigger fail_the_commit before insert on kernel_processed_messages
             for each row when (new.received_at = '{_faultyReceipt:O}') execute function fail_the_commit();
             """);
    }

    /// <summary>The services with the capability's store, its tables made.</summary>
    protected abstract IServiceProvider Services { get; }

    /// <summary>The decider the runner under test calls; one per test.</summary>
    protected CounterDecider Decider { get; } = new();

    /// <summary>The process beside the runner's.</summary>
    protected OutsideWriter<TStore> Outside => new(Services);

    /// <summary>Hands a command to the runner under test, for the counter <paramref name="counterId"/>.</summary>
    protected abstract Task<HandlingResult> CommandAsync(Guid counterId, Message<RaiseCounter> input);

    /// <summary>Hands a fact to the runner under test, for the counter <paramref name="counterId"/>.</summary>
    protected abstract Task<HandlingResult> FactAsync(Guid counterId, Message<Counted> input);

    [Fact]
    public async Task Two_inputs_at_once_lose_no_update()
    {
        var counter = Guid.NewGuid();
        await FactAsync(counter, Fact(1));

        var results = await Task.WhenAll(
            Task.Run(() => FactAsync(counter, Fact(10)), Cancellation),
            Task.Run(() => FactAsync(counter, Fact(100)), Cancellation));

        Assert.All(results, result => Assert.IsType<HandlingResult.Done>(result));
        Assert.Equal([1, 10, 100], (await MovesAsync(counter)).Order());
    }

    [Fact]
    public async Task Two_first_inputs_at_once_both_count()
    {
        var counter = Guid.NewGuid();

        var results = await Task.WhenAll(
            Task.Run(() => FactAsync(counter, Fact(10)), Cancellation),
            Task.Run(() => FactAsync(counter, Fact(100)), Cancellation));

        Assert.All(results, result => Assert.IsType<HandlingResult.Done>(result));
        Assert.Equal([10, 100], (await MovesAsync(counter)).Order());
    }

    [Fact]
    public async Task A_stream_moved_after_the_load_is_decided_again_on_its_new_state()
    {
        var counter = Guid.NewGuid();
        await FactAsync(counter, Fact(1));
        ActOnNextDecision(() => Outside.Move(counter, 2));

        var result = await CommandAsync(counter, Command(10));

        Assert.IsType<HandlingResult.Done>(result);
        Assert.Equal([0, 1, 3], States());
        Assert.Equal([1, 2, 7], await MovesAsync(counter));
    }

    [Fact]
    public async Task A_stream_created_after_the_load_is_never_overwritten()
    {
        var counter = Guid.NewGuid();
        ActOnNextDecision(() => Outside.Move(counter, 2));

        var result = await CommandAsync(counter, Command(10));

        Assert.IsType<HandlingResult.Done>(result);
        Assert.Equal([0, 2], States());
        Assert.Equal([2, 8], await MovesAsync(counter));
    }

    [Fact]
    public async Task An_answer_without_events_is_not_committed_on_a_stale_state()
    {
        var counter = Guid.NewGuid();
        await FactAsync(counter, Fact(5));
        ActOnNextDecision(() => Outside.Move(counter, -3));

        var result = await CommandAsync(counter, Command(5));

        Assert.IsType<HandlingResult.Done>(result);
        Assert.Equal([5, -3, 3], await MovesAsync(counter));
    }

    [Fact]
    public async Task A_fault_at_the_commit_leaves_nothing_and_a_retry_is_handled()
    {
        var counter = Guid.NewGuid();
        var input = Command(10);
        var faulty = input with { ReceivedAt = _faultyReceipt };

        await Assert.ThrowsAnyAsync<Exception>(() => CommandAsync(counter, faulty));

        Assert.Empty(await MovesAsync(counter));
        Assert.Null(await Outside.ProcessedAsync(input, Cancellation));

        Assert.IsType<HandlingResult.Done>(await CommandAsync(counter, input));
        Assert.Equal([10], await MovesAsync(counter));
        Assert.NotNull(await Outside.ProcessedAsync(input, Cancellation));
    }

    [Fact]
    public async Task A_command_repeated_is_already_done_and_the_decider_is_not_called()
    {
        var counter = Guid.NewGuid();
        var input = Command(10);
        await CommandAsync(counter, input);

        var result = await CommandAsync(counter, input);

        Assert.IsType<HandlingResult.AlreadyDone>(result);
        Assert.Single(Decider.Calls);
        Assert.Equal([10], await MovesAsync(counter));
    }

    [Fact]
    public async Task A_fact_repeated_changes_nothing()
    {
        var counter = Guid.NewGuid();
        var input = Fact(10);
        await FactAsync(counter, input);

        var result = await FactAsync(counter, input);

        Assert.IsType<HandlingResult.AlreadyDone>(result);
        Assert.Equal([10], await MovesAsync(counter));
    }

    [Fact]
    public async Task A_twin_committed_after_the_load_is_already_done()
    {
        var counter = Guid.NewGuid();
        var input = Command(10);
        ActOnNextDecision(() => Outside.CommitTwin(input, counter));

        var result = await CommandAsync(counter, input);

        Assert.IsType<HandlingResult.AlreadyDone>(result);
        Assert.Empty(await MovesAsync(counter));
    }

    [Fact]
    public async Task The_same_key_with_another_body_is_an_error()
    {
        var counter = Guid.NewGuid();
        var input = Command(10);
        await CommandAsync(counter, input);

        var result = await CommandAsync(counter, input with { Body = new RaiseCounter(20), RequestHash = [2] });

        Assert.Equal(new HandlingResult.KeyReused(typeof(RaiseCounter).FullName!), result);
        Assert.Single(Decider.Calls);
        Assert.Equal([10], await MovesAsync(counter));
    }

    [Fact]
    public async Task A_goal_reached_is_already_so_with_its_code_and_is_recorded()
    {
        var counter = Guid.NewGuid();
        await FactAsync(counter, Fact(10));
        var input = Command(10);

        var result = await CommandAsync(counter, input);

        Assert.Equal(new HandlingResult.AlreadySo("AlreadyReached"), result);
        Assert.Equal([10], await MovesAsync(counter));
        Assert.NotNull(await Outside.ProcessedAsync(input, Cancellation));
    }

    [Fact]
    public async Task A_refused_command_writes_nothing_and_its_repeat_is_decided_again()
    {
        var counter = Guid.NewGuid();
        var input = Command(CounterDecider.Limit + 1);

        var first = await CommandAsync(counter, input);
        var second = await CommandAsync(counter, input);

        Assert.Equal(new HandlingResult.Rejected("OverLimit"), first);
        Assert.Equal(first, second);
        Assert.Equal(2, Decider.Calls.Count);
        Assert.Empty(await MovesAsync(counter));
        Assert.Null(await Outside.ProcessedAsync(input, Cancellation));
    }

    [Fact]
    public async Task The_decider_s_now_is_the_input_s_and_its_kind_the_entry_s()
    {
        var counter = Guid.NewGuid();

        await CommandAsync(counter, Command(10));
        await FactAsync(counter, Fact(1));

        Assert.All(Decider.Calls, call => Assert.Equal((_receivedAt, counter), (call.Context.ReceivedAt, call.Context.StreamId)));
        Assert.Equal([InputKind.Command, InputKind.Fact], Decider.Calls.Select(call => call.Context.Kind));
    }

    /// <summary>A person's command with its own key.</summary>
    protected static Message<RaiseCounter> Command(int to)
    {
        var id = Ids.OwnerAction(_personId, Guid.NewGuid().ToString());
        return new(id, id, id, _receivedAt, new Actor.Person(_personId), new RaiseCounter(to)) { RequestHash = [1] };
    }

    /// <summary>A fact of the system's with its own <c>Id</c>.</summary>
    protected static Message<Counted> Fact(int by)
    {
        var id = Ids.TimerFire(Guid.NewGuid());
        return new(id, id, id, _receivedAt, Actor.System.Instance, new Counted(by));
    }

    /// <summary>The counter's events, in order.</summary>
    protected Task<IReadOnlyList<int>> MovesAsync(Guid counterId) => Outside.MovesAsync(counterId, Cancellation);

    private static CancellationToken Cancellation => TestContext.Current.CancellationToken;

    /// <summary>Acts once: inside the next decision, between its load and its commit.</summary>
    private void ActOnNextDecision(Action act)
    {
        var next = Decider.Calls.Count + 1;
        Decider.Deciding = call =>
        {
            if (call == next)
            {
                act();
            }
        };
    }

    private IEnumerable<int> States() => Decider.Calls.Select(call => call.State);
}
