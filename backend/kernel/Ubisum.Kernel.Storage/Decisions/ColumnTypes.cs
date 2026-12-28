using NpgsqlTypes;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The PostgreSQL type of a declared column, by its property's .NET type: the Kernel's own closed list (Kernel spec
/// 5.4). Weasel's mapping is not used: it makes a <c>byte[]</c> a <c>smallint[]</c> and a <c>string</c> a
/// <c>varchar</c> (9.51). A type joins the list with the first column that needs it.
/// </summary>
internal static class ColumnTypes
{
    private static readonly Dictionary<Type, ColumnType> _types = new()
    {
        [typeof(bool)] = new("boolean", NpgsqlDbType.Boolean),
        [typeof(int)] = new("integer", NpgsqlDbType.Integer),
        [typeof(long)] = new("bigint", NpgsqlDbType.Bigint),
        [typeof(double)] = new("double precision", NpgsqlDbType.Double),
        [typeof(string)] = new("text", NpgsqlDbType.Text),
        [typeof(Guid)] = new("uuid", NpgsqlDbType.Uuid),
        [typeof(DateTimeOffset)] = new("timestamptz", NpgsqlDbType.TimestampTz),
        [typeof(byte[])] = new("bytea", NpgsqlDbType.Bytea),
        [typeof(long[])] = new("bigint[]", NpgsqlDbType.Array | NpgsqlDbType.Bigint),
    };

    /// <summary>
    /// Not in the list by a .NET type, for it is a <c>string</c> too: <see cref="TableColumns{TRow}.JsonColumn"/> asks
    /// for it.
    /// </summary>
    public static ColumnType Json { get; } = new("jsonb", NpgsqlDbType.Jsonb);

    /// <summary>The type for <paramref name="type"/>; <c>int?</c> has <c>int</c>'s.</summary>
    /// <param name="column">The column's name, for the refusal.</param>
    /// <param name="type">The property's type.</param>
    /// <exception cref="ArgumentException">The type is not in the list.</exception>
    public static ColumnType Of(string column, Type type) =>
        _types.GetValueOrDefault(Nullable.GetUnderlyingType(type) ?? type)
        ?? throw new ArgumentException(
            $"The column {column} is a {type.Name}; a column can be " +
            $"{string.Join(", ", _types.Keys.Select(known => known.Name))} (Kernel spec 5.4).",
            nameof(type));
}

/// <summary>A column's type: its name in the table's DDL, and the type its values are sent with.</summary>
internal sealed record ColumnType(string Name, NpgsqlDbType Parameter);
