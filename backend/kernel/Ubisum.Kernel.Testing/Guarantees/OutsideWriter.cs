using Marten;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// Another process, as a guarantee test sees it: it commits to the capability's database behind the runner's back and
/// reads what is there. Its synchronous methods are for <see cref="CounterDecider.Deciding"/>,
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

    private static void Apart(Func<Task> work)
    {
        Task running;
        using (ExecutionContext.SuppressFlow())
        {
            running = Task.Run(work);
        }

        running.GetAwaiter().GetResult();
    }

    private async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken) =>
        await services.GetRequiredKeyedService<CapabilityDataSources>(typeof(TStore))
            .Pooled.OpenConnectionAsync(cancellationToken);
}
