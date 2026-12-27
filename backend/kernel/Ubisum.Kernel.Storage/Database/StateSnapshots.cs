using System.Data;
using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Opens the state's snapshots of a capability (Kernel spec 5.3; 4.3 step 1), the Kernel's one read transaction. Bound to
/// the capability by its store's marker and registered with it by <c>AddCapabilityStore&lt;TStore&gt;</c>.
/// </summary>
/// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
public sealed class StateSnapshots<TStore>
    where TStore : class, ICapabilityStore
{
    private readonly TStore _store;

    private readonly CapabilityDataSources _dataSources;

    private readonly NamedQueries _queries;

    internal StateSnapshots(TStore store, CapabilityDataSources dataSources, NamedQueries queries)
    {
        _store = store;
        _dataSources = dataSources;
        _queries = queries;
    }

    /// <summary>
    /// A <c>REPEATABLE READ READ ONLY</c> transaction on a connection of its own, before the unit of work begins. The
    /// caller owns the snapshot and disposes it at once, so one flow never holds two connections.
    /// </summary>
    /// <param name="cancellationToken">The input's handling budget.</param>
    public async Task<StateSnapshot> OpenAsync(CancellationToken cancellationToken)
    {
        var connection = await _dataSources.Pooled.OpenConnectionAsync(cancellationToken);
        try
        {
            var transaction = await connection.BeginTransactionAsync(IsolationLevel.RepeatableRead, cancellationToken);
            await SetReadOnlyAsync(connection, cancellationToken);
            return new StateSnapshot(_store, _queries, connection, transaction);
        }
        catch
        {
            await connection.DisposeAsync();
            throw;
        }
    }

    /// <summary>Npgsql begins a transaction by its isolation level only. This takes no snapshot yet: the first read does.</summary>
    private static async Task SetReadOnlyAsync(NpgsqlConnection connection, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand("set transaction read only", connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }
}
