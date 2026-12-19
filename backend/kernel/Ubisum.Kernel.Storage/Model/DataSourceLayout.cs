namespace Ubisum.Kernel.Storage;

/// <summary>A capability's data sources on its runtime role (Kernel spec 5.11, "Two kinds of connection").</summary>
public enum DataSourceLayout
{
    /// <summary>
    /// <c>PooledPort</c> equals <c>DirectPort</c> (the POC): one data source, no second Npgsql pool to one database.
    /// </summary>
    One = 1,

    /// <summary>
    /// The ports differ (from the pilot, PgBouncer on 6432): a pooled data source through PgBouncer and a direct one
    /// for what keeps a session — Wolverine's background agents.
    /// </summary>
    PooledAndDirect = 2,
}
