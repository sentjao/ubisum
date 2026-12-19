using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The capability's data sources on its runtime role, as connection strings (Kernel spec 5.9, 5.11). Pure: it builds
/// text and opens nothing.
/// </summary>
public static class DataSourcePlan
{
    /// <summary>
    /// Each data source's ceiling: 2 (5.9; the author, 27.11). The configuration equals the physical sessions.
    /// </summary>
    public const int MaximumPoolSize = 2;

    /// <summary>One data source when the ports are equal (the POC), two when they differ (from the pilot).</summary>
    public static DataSourceLayout LayoutOf(CapabilityDatabase database) =>
        database.PooledPort == database.DirectPort ? DataSourceLayout.One : DataSourceLayout.PooledAndDirect;

    /// <summary>
    /// The pooled data source: the units of work and the reads; with <see cref="DataSourceLayout.One"/> also what keeps
    /// a session. Through PgBouncer, a returned connection is not reset (<c>No Reset On Close</c>, 5.11).
    /// </summary>
    public static string PooledConnectionString(CapabilityDatabase database) =>
        Build(database, database.PooledPort, noResetOnClose: LayoutOf(database) == DataSourceLayout.PooledAndDirect);

    /// <summary>The direct data source: Wolverine's background agents, past PgBouncer (5.11).</summary>
    public static string DirectConnectionString(CapabilityDatabase database) =>
        Build(database, database.DirectPort, noResetOnClose: false);

    /// <summary>Why this package cannot build the data sources yet, or null when it can.</summary>
    public static string? FindUnsupported(CapabilityDatabase database) =>
        database.Authentication switch
        {
            DatabaseAuthentication.Password => null,
            _ => $"The authentication mode in {database.Path} is {database.Authentication}: not supported yet " +
                 "(plan row 1.8b, the Entra token)",
        };

    private static string Build(CapabilityDatabase database, int port, bool noResetOnClose) =>
        new NpgsqlConnectionStringBuilder
        {
            Host = database.Server,
            Port = port,
            Database = database.DatabaseName,
            Username = database.RuntimeRole.Name,
            Password = database.Password,
            Pooling = true,
            MaxPoolSize = MaximumPoolSize,
            NoResetOnClose = noResetOnClose,
        }.ConnectionString;
}
