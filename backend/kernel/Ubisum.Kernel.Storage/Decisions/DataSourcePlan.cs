using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The capability's data source on its runtime role, as a connection string (Kernel spec 5.7, 5.9, 5.11). Pure: it
/// builds text and opens nothing.
/// </summary>
public static class DataSourcePlan
{
    /// <summary>
    /// The data source's ceiling: 2 (5.9; the author, 27.11). The configuration equals the physical sessions.
    /// </summary>
    public const int MaximumPoolSize = 2;

    /// <summary>
    /// What an Entra token for PostgreSQL is asked for: Azure Database for PostgreSQL's resource (5.7;
    /// martendb.io/configuration/azure-managed-identity).
    /// </summary>
    public const string EntraTokenScope = "https://ossrdbms-aad.database.windows.net/.default";

    /// <summary>
    /// The capability's database under its runtime role, pooled, at most <see cref="MaximumPoolSize"/> connections. The
    /// password is the configured one in the Password mode; in the EntraToken mode there is none, the token being taken
    /// at each opening (<see cref="EntraTokenPassword"/>).
    /// </summary>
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
}
