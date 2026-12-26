using Marten.Exceptions;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>
/// The database's transient failure outside the commit leaves the runner as <see cref="TransientHandlingException"/>
/// (Kernel spec 4.3, 9.3 item 1), wherever the runner reads: the opening of the snapshot, the stream inside Marten, the
/// winner's row after a twin's refusal. Real failures of PostgreSQL 18; the whole list is
/// <see cref="TransientFailureExtensionsTests"/>.
/// </summary>
public sealed class InputRunnerTransientFailureTests : IAsyncDisposable
{
    private readonly CounterDatabase _database;

    private readonly ListLogger<UnitOfWorkExecutor<ICounterStore>> _executorLog = new();

    private readonly CounterDecider _decider = new();

    private readonly Guid _counter = Guid.NewGuid();

    private readonly ServiceProvider _services;

    public InputRunnerTransientFailureTests(CounterDatabase database)
    {
        _database = database;
        _services = database.Services(new ServiceCollection()
            .AddLogging()
            .AddSingleton<ILogger<UnitOfWorkExecutor<ICounterStore>>>(_executorLog));
    }

    private InputRunner<ICounterStore> Runner => _services.GetRequiredService<InputRunner<ICounterStore>>();

    public ValueTask DisposeAsync() => _services.DisposeAsync();

    [Fact]
    public async Task A_connection_lost_before_the_load_is_transient_and_the_same_input_then_passes()
    {
        var input = Inputs.Fact(10);
        await _database.EndBackendAsync(await PooledBackendAsync());

        var failure = await FailureOfAsync(input);

        Assert.True(failure.InnerException!.IsTransientFailure());
        Assert.Empty(_decider.Calls);
        Assert.IsType<HandlingResult.Done>(await Runner.FactAsync(_decider, _counter, input));
    }

    [Fact]
    public async Task The_server_s_limit_on_the_stream_s_read_is_transient_and_its_SQLSTATE_is_in_the_message()
    {
        var failure = await FailureOfStreamReadAsync("pg_cancel_backend");

        Assert.Contains("(57014)", failure.Message, StringComparison.Ordinal);
        Assert.IsType<MartenCommandException>(failure.InnerException);
    }

    /// <summary>Marten's repeat on the lost connection hides the server's 57P01; the snapshot tells it all the same.</summary>
    [Fact]
    public async Task A_connection_lost_during_the_stream_s_read_is_transient()
    {
        var failure = await FailureOfStreamReadAsync("pg_terminate_backend");

        Assert.IsType<InvalidOperationException>(failure.InnerException);
    }

    [Fact]
    public async Task A_connection_lost_before_the_winner_s_row_is_read_is_transient()
    {
        var input = Inputs.Fact(10);
        await Runner.FactAsync(_decider, _counter, input);
        var backend = await PooledBackendAsync();
        _executorLog.Writing = () => EndAfterMartensOwnWriteAsync(backend).GetAwaiter().GetResult();

        var failure = await FailureOfAsync(input);

        Assert.True(failure.InnerException!.IsTransientFailure());
        Assert.Equal(2, _decider.Calls.Count);
    }

    [Fact]
    public async Task A_connection_lost_before_the_commit_is_told_once_as_an_unknown_outcome()
    {
        var backend = await PooledBackendAsync();
        _decider.Deciding = _ => _database.EndBackendAsync(backend).GetAwaiter().GetResult();

        var failure = await FailureOfAsync(Inputs.Fact(10));

        Assert.Contains("is unknown", failure.Message, StringComparison.Ordinal);
        Assert.True(failure.InnerException!.IsTransientFailure());
        Assert.IsNotType<TransientHandlingException>(failure.InnerException);
    }

    private Task<TransientHandlingException> FailureOfAsync(Message<Counted> input) =>
        Assert.ThrowsAsync<TransientHandlingException>(() => Runner.FactAsync(_decider, _counter, input));

    /// <summary>The runner's failure when its read of the stream, held by a lock, is cut by the server.</summary>
    /// <param name="cut">PostgreSQL's function that cuts: the statement alone, or the whole backend.</param>
    private async Task<TransientHandlingException> FailureOfStreamReadAsync(string cut)
    {
        var backend = await PooledBackendAsync();
        await using var locked = await _database.LockEventsAsync();
        var failing = FailureOfAsync(Inputs.Fact(10));
        await _database.CutWhenBlockedAsync(backend, cut);
        return await failing;
    }

    /// <summary>
    /// After a refused commit Marten writes its tombstone stream in the background, on the pool's connection (9.64.1). Cut
    /// before that write, the connection fails it and leaves the pool, and the runner reads the winner's row on a new one.
    /// </summary>
    private async Task EndAfterMartensOwnWriteAsync(int backend)
    {
        await _database.WaitForCommitAsync(backend);
        await _database.EndBackendAsync(backend);
    }

    /// <summary>The one connection in this test's own pool, given back to it: the runner's next.</summary>
    private async Task<int> PooledBackendAsync()
    {
        await using var connection = await _services
            .GetRequiredKeyedService<CapabilityDataSources>(typeof(ICounterStore))
            .Pooled.OpenConnectionAsync(TestContext.Current.CancellationToken);
        return connection.ProcessID;
    }
}
