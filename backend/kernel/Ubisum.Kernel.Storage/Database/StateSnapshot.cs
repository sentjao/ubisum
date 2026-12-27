using System.Data;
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
public sealed class StateSnapshot : ISnapshotReader, IAsyncDisposable
{
    private readonly IDocumentStore _store;

    private readonly NamedQueries _queries;

    private readonly NpgsqlTransaction _transaction;

    internal StateSnapshot(
        IDocumentStore store,
        NamedQueries queries,
        NpgsqlConnection connection,
        NpgsqlTransaction transaction)
    {
        _store = store;
        _queries = queries;
        Connection = connection;
        _transaction = transaction;
    }

    /// <summary>The snapshot's connection, for the Kernel's own statements (<c>ProcessedMessages.ReadAsync</c>).</summary>
    public NpgsqlConnection Connection { get; }

    /// <summary>The stream's events and its version; with no events the version is 0.</summary>
    /// <param name="streamId">The stream.</param>
    /// <param name="cancellationToken">The input's handling budget.</param>
    /// <exception cref="TransientHandlingException">The connection was lost during the read.</exception>
    public async Task<LoadedStream> LoadStreamAsync(Guid streamId, CancellationToken cancellationToken)
    {
        var events = await FetchAsync(streamId, cancellationToken);
        return new LoadedStream(streamId, events.Count == 0 ? 0 : events[^1].Version, [.. events.Select(e => e.Data)]);
    }

    /// <inheritdoc />
    public Task<IReadOnlyList<TRow>> ReadAsync<TRow>(RowQuery query, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(query);
        return DapperRows.ReadAsync<TRow>(
            _transaction,
            _queries.SqlOf<TRow>(query.Name),
            query.Parameters,
            cancellationToken);
    }

    public async ValueTask DisposeAsync()
    {
        await _transaction.DisposeAsync();
        await Connection.DisposeAsync();
    }

    /// <summary>
    /// Marten repeats a failed read (its <c>ResiliencePipeline</c>), here on the snapshot's own connection. Lost, it
    /// answers the repeat with "Connection is not open", and that replaces the server's or the network's failure, so
    /// nobody above could tell it is transient (Marten 9.64.1; Kernel spec 9.3 item 1). Only the connection's state still
    /// tells.
    /// </summary>
    private async Task<IReadOnlyList<IEvent>> FetchAsync(Guid streamId, CancellationToken cancellationToken)
    {
        try
        {
            // Marten only reads in our transaction here; a commit is always Marten's own (5.2 item 8).
            await using var session = _store.QuerySession(SessionOptions.ForTransaction(_transaction));
            return await session.Events.FetchStreamAsync(streamId, token: cancellationToken);
        }
        catch (InvalidOperationException repeated) when (Connection.FullState == ConnectionState.Broken)
        {
            throw new TransientHandlingException($"The connection was lost while the stream {streamId} was read", repeated);
        }
    }
}
