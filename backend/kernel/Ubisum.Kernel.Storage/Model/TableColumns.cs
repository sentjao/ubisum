namespace Ubisum.Kernel.Storage;

/// <summary>
/// A table's columns (Kernel spec 5.4; the author, 26.12). One line gives both the column in the database and the value
/// the writer puts into it. The name is always explicit: one taken from the property would make a new, empty column
/// after a rename in the IDE. The column's type follows the property's, by the Kernel's closed list
/// (<see cref="ColumnTypes"/>); any other type is refused. Only <c>jsonb</c> has a method of its own,
/// <see cref="JsonColumn"/>: its property is a <c>string</c>, as a <c>text</c> column's is.
/// </summary>
/// <typeparam name="TRow">The table's row.</typeparam>
public sealed class TableColumns<TRow>
{
    private readonly List<TableColumn<TRow>> _columns = [];

    internal TableColumns()
    {
    }

    internal IReadOnlyList<TableColumn<TRow>> All => _columns;

    /// <summary>
    /// A column of the primary key. All of them together are one composite key, in the order declared.
    /// </summary>
    public TableColumns<TRow> KeyColumn<TValue>(string name, Func<TRow, TValue> value)
        where TValue : notnull =>
        Add(name, value, isKey: true, isNullable: false);

    /// <summary>A <c>NOT NULL</c> column. Over a nullable property it does not compile.</summary>
    public TableColumns<TRow> Column<TValue>(string name, Func<TRow, TValue> value)
        where TValue : notnull =>
        Add(name, value, isKey: false, isNullable: false);

    /// <summary>A column that may hold <c>NULL</c>, the only way to one.</summary>
    public TableColumns<TRow> NullableColumn<TValue>(string name, Func<TRow, TValue?> value) =>
        Add(name, value, isKey: false, isNullable: true);

    /// <summary>
    /// A <c>NOT NULL</c> column of <c>jsonb</c>, which SQL can look into; the row holds the JSON's text. PostgreSQL keeps
    /// what the JSON says, not its text: read back, its spaces and the order of its fields may differ. It refuses a text
    /// that is not JSON, and the character U+0000 in a string.
    /// </summary>
    public TableColumns<TRow> JsonColumn(string name, Func<TRow, string> value) =>
        Add(name, ColumnTypes.Json, value, isKey: false, isNullable: false);

    private TableColumns<TRow> Add<TValue>(
        string name,
        Func<TRow, TValue?> value,
        bool isKey,
        bool isNullable) =>
        Add(name, ColumnTypes.Of(name, typeof(TValue)), value, isKey, isNullable);

    private TableColumns<TRow> Add<TValue>(
        string name,
        ColumnType type,
        Func<TRow, TValue?> value,
        bool isKey,
        bool isNullable)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(name);
        ArgumentNullException.ThrowIfNull(value);
        ThrowIfDeclared(name);
        _columns.Add(new TableColumn<TRow>(name, type, isKey, isNullable, row => value(row)));
        return this;
    }

    private void ThrowIfDeclared(string name)
    {
        if (_columns.Any(column => string.Equals(column.Name, name, StringComparison.OrdinalIgnoreCase)))
        {
            throw new ArgumentException($"The column {name} is declared twice.", nameof(name));
        }
    }
}

/// <summary>One declared column: its place in the database, and its value in a row.</summary>
/// <param name="Name">The column's name.</param>
/// <param name="Type">The column's type, of the closed list (<see cref="ColumnTypes"/>).</param>
/// <param name="IsKey">Whether it belongs to the primary key.</param>
/// <param name="IsNullable">Whether it may hold <c>NULL</c>.</param>
/// <param name="ValueIn">The column's value in a row.</param>
internal sealed record TableColumn<TRow>(
    string Name,
    ColumnType Type,
    bool IsKey,
    bool IsNullable,
    Func<TRow, object?> ValueIn);
