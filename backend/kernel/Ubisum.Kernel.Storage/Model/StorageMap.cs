namespace Ubisum.Kernel.Storage;

/// <summary>
/// A capability's declarations of its storage (Kernel spec 5.4), as EF Core's <c>ModelBuilder</c>. Read once, at
/// registration, so a declaration that cannot be used refuses the start. Today it holds the tables and the named queries;
/// the write models, the documents and the retention come each with its first user.
/// </summary>
public sealed class StorageMap
{
    /// <summary>The Kernel's own tables lie in the same schema (5.6 item 4), under this prefix.</summary>
    private const string _kernelPrefix = "kernel_";

    private readonly List<TableDeclaration> _tables = [];

    internal StorageMap()
    {
    }

    internal IReadOnlyList<TableDeclaration> Tables => _tables;

    internal NamedQueries Queries { get; } = new();

    /// <summary>
    /// Declares a table of rows <typeparamref name="TRow"/>: the start's migration makes it, and
    /// <see cref="ITableWriter{TRow}"/> writes it.
    /// </summary>
    /// <typeparam name="TRow">The row; one table per row type.</typeparam>
    /// <param name="name">The table's name in the database: <c>processed_ranges</c>.</param>
    /// <param name="columns">Declares the columns, at least one of them the key's.</param>
    /// <exception cref="ArgumentException">The name is the Kernel's or taken, or no column is the key's.</exception>
    public void Table<TRow>(string name, Action<TableColumns<TRow>> columns)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(name);
        ArgumentNullException.ThrowIfNull(columns);
        ThrowIfKernels(name);
        ThrowIfDeclared(name);
        var declared = new TableColumns<TRow>();
        columns(declared);
        ThrowIfWithoutKey(name, declared);
        _tables.Add(new TableDeclaration<TRow>(name, declared.All));
    }

    /// <summary>
    /// Declares a query, the only SQL a reader runs: <c>select device_id, ranges from processed_ranges where device_id =
    /// @deviceId</c>. Its columns are the row's constructor parameters, in their order, <c>device_id</c> for
    /// <c>DeviceId</c> (or an alias, <c>as</c>); any others are refused when it is read.
    /// </summary>
    /// <typeparam name="TRow">The row, a positional record; it need not be a table's.</typeparam>
    /// <param name="name">The query's name, one per row type: <c>by-device</c>.</param>
    /// <param name="sql">The SQL, with <c>@name</c> for each parameter.</param>
    /// <exception cref="ArgumentException">The name is taken, or the row has a parameterless constructor.</exception>
    public void Query<TRow>(string name, string sql)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(name);
        ArgumentException.ThrowIfNullOrWhiteSpace(sql);
        ThrowIfFilledByProperties<TRow>(name);
        Queries.Add<TRow>(name, sql);
    }

    private static void ThrowIfKernels(string name)
    {
        if (name.StartsWith(_kernelPrefix, StringComparison.OrdinalIgnoreCase))
        {
            throw new ArgumentException(
                $"The table {name}: the prefix {_kernelPrefix} is the Kernel's own.",
                nameof(name));
        }
    }

    private void ThrowIfDeclared(string name)
    {
        if (_tables.Any(table => string.Equals(table.Name, name, StringComparison.OrdinalIgnoreCase)))
        {
            throw new ArgumentException($"The table {name} is declared twice.", nameof(name));
        }
    }

    /// <summary>
    /// Dapper would fill such a row by its properties, and leave one without a column at its default, silently.
    /// </summary>
    private static void ThrowIfFilledByProperties<TRow>(string name)
    {
        if (typeof(TRow).GetConstructor(Type.EmptyTypes) is not null)
        {
            throw new ArgumentException(
                $"The query {name}: {typeof(TRow).Name} has a parameterless constructor; a row is a positional record.",
                nameof(name));
        }
    }

    private static void ThrowIfWithoutKey<TRow>(string name, TableColumns<TRow> columns)
    {
        if (!columns.All.Any(column => column.IsKey))
        {
            throw new ArgumentException(
                $"The table {name} has no {nameof(columns.KeyColumn)}.",
                nameof(columns));
        }
    }
}
