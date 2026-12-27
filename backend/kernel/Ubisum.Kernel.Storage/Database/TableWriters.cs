using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The writers of one capability's tables by their rows' types (Kernel spec 5.1, 5.4; the author, 27.12), for the runner:
/// it learns a changed row's type only from the decision (4.9). It holds the tables of the capability's own storage map
/// and no other's, so a decision that changes another capability's row is refused here and not by PostgreSQL. Bound to the
/// capability by its store's marker and registered with it by <c>AddCapabilityStore&lt;TStore&gt;</c>.
/// </summary>
/// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
public sealed class TableWriters<TStore>
    where TStore : class, ICapabilityStore
{
    /// <summary>The value under the type <c>TRow</c> is always an <c>ITableWriter&lt;TRow&gt;</c>.</summary>
    private readonly Dictionary<Type, object> _writers;

    private readonly IReadOnlyList<TableDeclaration> _tables;

    internal TableWriters(IReadOnlyList<TableDeclaration> tables, string schema)
    {
        _tables = tables;
        _writers = tables.ToDictionary(table => table.RowType, table => table.WriterIn(schema));
    }

    /// <summary>The writer of the table declared for <typeparamref name="TRow"/>.</summary>
    /// <exception cref="InvalidOperationException">The capability's storage map declares no such table.</exception>
    public ITableWriter<TRow> Of<TRow>() =>
        _writers.TryGetValue(typeof(TRow), out var writer)
            ? (ITableWriter<TRow>)writer
            : throw new InvalidOperationException(
                $"{TStore.Capability} has no table of {typeof(TRow).Name}: declare it in its storage map, "
                + $"{nameof(StorageMap.Table)}<{typeof(TRow).Name}> (Kernel spec 5.4)");

    /// <summary>
    /// The commit was refused by the primary key of one of these tables (4.3 step 7; the author, 27.12): another commit
    /// has written a row with the key of one written here. A processed <c>Id</c>'s key is not one of them: that is a
    /// twin (<see cref="ProcessedRow.IsTwin"/>). The schema is not compared: a capability's database has one such table.
    /// </summary>
    /// <param name="refused">The commit's outcome.</param>
    public bool IsTakenKey(CommitOutcome.Refused refused)
    {
        ArgumentNullException.ThrowIfNull(refused);
        var server = refused.Server;
        return server.SqlState == PostgresErrorCodes.UniqueViolation
               && _tables.Any(table => table.Name == server.TableName && table.PrimaryKeyName == server.ConstraintName);
    }
}
