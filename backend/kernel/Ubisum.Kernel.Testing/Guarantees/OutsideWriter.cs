using Marten;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// Another process, as a guarantee test sees it: it commits to the capability's database behind the runner's back, may
/// break the runner's commit, and reads what is there. Its synchronous methods are for <see cref="CounterDecider.Deciding"/>,
/// which is not asynchronous; they run outside the runner's flow, so its unit of work does not count as theirs.
/// </summary>
/// <typeparam name="TStore">The capability's store marker.</typeparam>
public sealed class OutsideWriter<TStore>(IServiceProvider services)
    where TStore : class, ICapabilityStore
{
    private TStore Store => services.GetRequiredService<TStore>();

    /// <summary>Appends one event to the counter, creating it if it is not there.</summary>
    public void Move(Guid counterId, int by) =>
        Apart(async () =>
        {
            await using var session = Store.LightweightSession();
            session.Events.Append(counterId, new CounterMoved(by));
            await session.SaveChangesAsync();
        });

    /// <summary>Commits the input's processed row, as its twin in another process would.</summary>
    public void CommitTwin<T>(Message<T> input, Guid counterId) =>
        Apart(() => services.GetRequiredService<UnitOfWorkExecutor<TStore>>().ExecuteAsync(
            input,
            (unitOfWork, _) =>
            {
                services.GetRequiredService<ProcessedMessages<TStore>>().Record(unitOfWork, input, counterId.ToString());
                return Task.CompletedTask;
            },
            CancellationToken.None));

    /// <summary>The counter's events, in order.</summary>
    public async Task<IReadOnlyList<int>> MovesAsync(Guid counterId, CancellationToken cancellationToken)
    {
        await using var session = Store.QuerySession();
        var events = await session.Events.FetchStreamAsync(counterId, token: cancellationToken);
        return [.. events.Select(e => ((CounterMoved)e.Data).By)];
    }

    /// <summary>The input's processed row, or null.</summary>
    public async Task<ProcessedRow?> ProcessedAsync<T>(Message<T> input, CancellationToken cancellationToken)
    {
        await using var connection = await OpenAsync(cancellationToken);
        return await services.GetRequiredService<ProcessedMessages<TStore>>()
            .ReadAsync(connection, input.Id, cancellationToken);
    }

    /// <summary>
    /// Until the returned fault is disposed, the server refuses this input's processed row — in the middle of the
    /// commit's batch, the events beside it. The database's user must own the table.
    /// </summary>
    public async Task<IAsyncDisposable> BreakCommitOfAsync<T>(Message<T> input, CancellationToken cancellationToken)
    {
        var schema = Store.Options.DatabaseSchemaName;
        var name = $"{schema}.fault_{input.Id.Value:N}";
        await ExecuteAsync(
            $"""
             create function {name}() returns trigger language plpgsql as
             $$ begin raise exception 'a fault injected at the commit' using errcode = '23514'; end $$;
             create trigger fault_{input.Id.Value:N} before insert on {schema}.kernel_processed_messages
             for each row when (new.id = '{input.Id.Value}') execute function {name}();
             """,
            cancellationToken);
        return new Fault(() => ExecuteAsync($"drop function {name}() cascade", CancellationToken.None));
    }

    private static void Apart(Func<Task> work)
    {
        Task running;
        using (ExecutionContext.SuppressFlow())
        {
            running = Task.Run(work);
        }

        running.GetAwaiter().GetResult();
    }

    private async Task ExecuteAsync(string sql, CancellationToken cancellationToken)
    {
        await using var connection = await OpenAsync(cancellationToken);
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }

    private async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken) =>
        await services.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore))
            .Pooled.OpenConnectionAsync(cancellationToken);

    private sealed class Fault(Func<Task> end) : IAsyncDisposable
    {
        public ValueTask DisposeAsync() => new(end());
    }
}
