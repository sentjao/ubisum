using Npgsql;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// A capability's processed table (Kernel spec 4.5): the runner records an input in its decision's unit of work and
/// reads an input's row in the state's snapshot (4.3 steps 0, 1, 6). Bound to the capability by its store's marker and
/// registered with it by <c>AddCapabilityStore&lt;TStore&gt;</c>.
/// </summary>
/// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
public sealed class ProcessedMessages<TStore>(TStore store, TimeProvider time)
    where TStore : class, ICapabilityStore
{
    private readonly string _table = $"{store.Options.DatabaseSchemaName}.{ProcessedTable.Name}";

    /// <summary>
    /// Queues the input's row into the unit of work. It reaches the database only with the decision, in the one
    /// commit, where a twin's committed row refuses it on the primary key (4.3 step 7, <see cref="ProcessedRow.IsTwin"/>).
    /// </summary>
    /// <param name="unitOfWork">The decision's unit of work.</param>
    /// <param name="input">The input decided.</param>
    /// <param name="streamId">Which instance decided it: the grain's key, the stream's <c>Id</c>.</param>
    public void Record<T>(UnitOfWork unitOfWork, Message<T> input, string streamId)
    {
        ArgumentNullException.ThrowIfNull(unitOfWork);
        ArgumentNullException.ThrowIfNull(input);
        ArgumentException.ThrowIfNullOrWhiteSpace(streamId);
        var (actorType, actorId) = ActorColumns.Of(input.Actor);
        unitOfWork.Session.QueueSqlCommand(
            $"""
             insert into {_table} (
                 id,
                 stream_id,
                 input_type,
                 body_hash,
                 actor_type,
                 actor_id,
                 received_at,
                 processed_at)
             values (?, ?, ?, ?, ?, ?, ?, ?)
             """,
            input.Id.Value,                             // id
            streamId,                                   // stream_id
            ProcessedRow.InputTypeOf<T>(),              // input_type
            input.RequestHash ?? (object)DBNull.Value,  // body_hash
            actorType,                                  // actor_type
            actorId ?? (object)DBNull.Value,            // actor_id
            input.ReceivedAt,                           // received_at
            time.GetUtcNow());                          // processed_at
    }

    /// <summary>
    /// The input's row, or null: one statement on the caller's connection, inside the state's snapshot (4.3 step 1).
    /// The connection and its transaction stay the caller's.
    /// </summary>
    /// <param name="connection">The caller's open connection, in its snapshot's transaction.</param>
    /// <param name="id">The input's <c>Id</c>.</param>
    /// <param name="cancellationToken">The input's handling budget.</param>
    public async Task<ProcessedRow?> ReadAsync(
        NpgsqlConnection connection,
        MessageId id,
        CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(connection);
        ArgumentNullException.ThrowIfNull(id);
        await using var command = new NpgsqlCommand($"select * from {_table} where id = @id", connection);
        command.Parameters.AddWithValue("id", id.Value);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        return await reader.ReadAsync(cancellationToken) ? RowOf(reader) : null;
    }

    /// <summary>The row's columns, read by name: a column a later version adds is not read.</summary>
    private static ProcessedRow RowOf(NpgsqlDataReader reader)
    {
        var bodyHash = reader.GetOrdinal("body_hash");
        var actorId = reader.GetOrdinal("actor_id");
        return new(
            MessageId.FromStorage(reader.GetGuid(reader.GetOrdinal("id"))),
            reader.GetString(reader.GetOrdinal("stream_id")),
            reader.GetString(reader.GetOrdinal("input_type")),
            reader.IsDBNull(bodyHash) ? null : reader.GetFieldValue<byte[]>(bodyHash),
            reader.GetString(reader.GetOrdinal("actor_type")),
            reader.IsDBNull(actorId) ? null : reader.GetGuid(actorId),
            reader.GetFieldValue<DateTimeOffset>(reader.GetOrdinal("received_at")),
            reader.GetFieldValue<DateTimeOffset>(reader.GetOrdinal("processed_at")));
    }
}
