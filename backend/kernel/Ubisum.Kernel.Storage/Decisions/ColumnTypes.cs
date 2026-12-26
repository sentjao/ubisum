namespace Ubisum.Kernel.Storage;

/// <summary>
/// The PostgreSQL type of a declared column, by its property's .NET type: the Kernel's own closed list (Kernel spec
/// 5.4). Weasel's mapping is not used: it makes a <c>byte[]</c> a <c>smallint[]</c> and a <c>string</c> a
/// <c>varchar</c> (9.51). A type joins the list with the first column that needs it.
/// </summary>
internal static class ColumnTypes
{
    private static readonly Dictionary<Type, string> _types = new()
    {
        [typeof(bool)] = "boolean",
        [typeof(int)] = "integer",
        [typeof(long)] = "bigint",
        [typeof(double)] = "double precision",
        [typeof(string)] = "text",
        [typeof(Guid)] = "uuid",
        [typeof(DateTimeOffset)] = "timestamptz",
        [typeof(byte[])] = "bytea",
    };

    /// <summary>The type for <paramref name="type"/>; <c>int?</c> has <c>int</c>'s.</summary>
    /// <param name="column">The column's name, for the refusal.</param>
    /// <param name="type">The property's type.</param>
    /// <exception cref="ArgumentException">The type is not in the list.</exception>
    public static string Of(string column, Type type) =>
        _types.GetValueOrDefault(Nullable.GetUnderlyingType(type) ?? type)
        ?? throw new ArgumentException(
            $"The column {column} is a {type.Name}; a column can be " +
            $"{string.Join(", ", _types.Keys.Select(known => known.Name))} (Kernel spec 5.4).",
            nameof(type));
}
