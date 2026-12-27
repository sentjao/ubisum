namespace Ubisum.Kernel.Storage;

/// <summary>
/// One of the storage map's named queries with its parameters (Kernel spec 5.4). The SQL itself stays in the map.
/// </summary>
public sealed record RowQuery
{
    private RowQuery(string name, object parameters)
    {
        Name = name;
        Parameters = parameters;
    }

    public string Name { get; }

    public object Parameters { get; }

    /// <summary>The query declared under <paramref name="name"/> for the rows read.</summary>
    /// <param name="name">The name in <see cref="StorageMap.Query{TRow}"/>: <c>by-device</c>.</param>
    /// <param name="parameters">
    /// Its properties are the SQL's parameters: <c>new { deviceId }</c> for <c>@deviceId</c>.
    /// </param>
    public static RowQuery Named(string name, object parameters)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(name);
        ArgumentNullException.ThrowIfNull(parameters);
        return new RowQuery(name, parameters);
    }
}
