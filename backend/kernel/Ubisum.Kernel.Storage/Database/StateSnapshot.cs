using JasperFx.Events;
using Marten;
using Marten.Services;
using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// One snapshot of a capability's database (Kernel spec 5.3; 4.3 step 1): every read in it sees the database as of the
/// first, so the parts of a decision's state never come from two moments. Its disposal ends the transaction and returns
/// the connection to the pool.
/// </summary>
public sealed class StateSnapshot : IAsyncDisposable
{
    private readonly IDocumentStore _store;

    private readonly NpgsqlTransaction _transaction;

    internal StateSnapshot(IDocumentStore store, NpgsqlConnection connection, NpgsqlTransaction transaction)
    {
        _store = store;
        Connection = connection;
        _transaction = transaction;
    }

    /// <summary>The snapshot's connection, for the Kernel's own statements (<c>ProcessedMessages.ReadAsync</c>).</summary>
    public NpgsqlConnection Connection { get; }

    /// <summary>The stream's events and its version; with no events the version is 0.</summary>
    /// <param name="streamId">The stream.</param>
    /// <param name="cancellationToken">The input's handling budget.</param>
    public async Task<LoadedStream> LoadStreamAsync(Guid streamId, CancellationToken cancellationToken)
    {
        // Marten only reads in our transaction here; a commit is always Marten's own (5.2 item 8).
        await using var session = _store.QuerySession(SessionOptions.ForTransaction(_transaction));
        IReadOnlyList<IEvent> events = await session.Events.FetchStreamAsync(streamId, token: cancellationToken);
        return new LoadedStream(streamId, events.Count == 0 ? 0 : events[^1].Version, [.. events.Select(e => e.Data)]);
    }

    public async ValueTask DisposeAsync()
    {
        await _transaction.DisposeAsync();
        await Connection.DisposeAsync();
    }
}
