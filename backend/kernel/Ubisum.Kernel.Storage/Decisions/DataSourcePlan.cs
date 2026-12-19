using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The capability's data source on its runtime role, as a connection string (Kernel spec 5.9, 5.11). Pure: it builds
/// text and opens nothing.
/// </summary>
public static class DataSourcePlan
{
    /// <summary>
    /// The data source's ceiling: 2 (5.9; the author, 27.11). The configuration equals the physical sessions.
    /// </summary>
    public const int MaximumPoolSize = 2;

    public static string ConnectionString(CapabilityDatabase database) =>
        new NpgsqlConnectionStringBuilder
        {
            Host = database.Server,
            Port = database.Port,
            Database = database.DatabaseName,
            Username = database.RuntimeRole.Name,
            Password = database.Password,
            Pooling = true,
            MaxPoolSize = MaximumPoolSize,
        }.ConnectionString;

    /// <summary>Why this package cannot build the data source yet, or null when it can.</summary>
    public static string? FindUnsupported(CapabilityDatabase database) =>
        database.Authentication switch
        {
            DatabaseAuthenticationMode.Password => null,
            _ => $"The authentication mode in {database.Path} is {database.Authentication}: not supported yet " +
                 "(plan row 1.8b, the Entra token)",
        };
}
