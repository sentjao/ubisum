using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// A capability's data source on its runtime role (Kernel spec 5.11), under two names. A consumer takes
/// <see cref="Pooled"/> for work that fits one transaction and <see cref="Direct"/> for what keeps a session. In the
/// POC both are the one data source; the pilot builds the second (the author, 19.12). Built once per capability and
/// disposed with the host's services, which closes its pool.
/// </summary>
public sealed class CapabilityDataSources(NpgsqlDataSource dataSource) : IAsyncDisposable
{
    /// <summary>The units of work and the reads.</summary>
    public NpgsqlDataSource Pooled => dataSource;

    /// <summary>What keeps a session: Wolverine's background agents.</summary>
    public NpgsqlDataSource Direct => dataSource;

    public static CapabilityDataSources Create(CapabilityDatabase database) =>
        new(NpgsqlDataSource.Create(DataSourcePlan.ConnectionString(database)));

    public ValueTask DisposeAsync() => dataSource.DisposeAsync();
}
