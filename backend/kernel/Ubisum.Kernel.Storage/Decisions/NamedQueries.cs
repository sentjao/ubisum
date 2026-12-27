namespace Ubisum.Kernel.Storage;

/// <summary>
/// The SQL of a storage map's queries (Kernel spec 5.4), by the row's type and the query's name: two row types may each
/// have a <c>by-device</c>.
/// </summary>
internal sealed class NamedQueries
{
    private readonly Dictionary<(Type Row, string Name), string> _sql = [];

    /// <exception cref="ArgumentException">The row type has a query of this name already.</exception>
    public void Add<TRow>(string name, string sql)
    {
        if (!_sql.TryAdd((typeof(TRow), name), sql))
        {
            throw new ArgumentException(
                $"The query {name} of {typeof(TRow).Name} is declared twice.",
                nameof(name));
        }
    }

    /// <exception cref="InvalidOperationException">No such query is declared.</exception>
    public string SqlOf<TRow>(string name) =>
        _sql.TryGetValue((typeof(TRow), name), out var sql)
            ? sql
            : throw new InvalidOperationException(
                $"There is no query {name} of {typeof(TRow).Name}: declare it in the capability's storage map, "
                + $"{nameof(StorageMap.Query)}<{typeof(TRow).Name}> (Kernel spec 5.4)");
}
