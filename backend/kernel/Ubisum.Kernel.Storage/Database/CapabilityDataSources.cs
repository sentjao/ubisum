using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// A capability's data sources on its runtime role (Kernel spec 5.11): one, or a pooled and a direct one. Built once per
/// capability and disposed with the host's services, which closes their pools. <see cref="Direct"/> is
/// <see cref="Pooled"/> when the ports are equal (the POC).
/// </summary>
public sealed class CapabilityDataSources : IAsyncDisposable
{
    private CapabilityDataSources(NpgsqlDataSource pooled, NpgsqlDataSource direct)
    {
        Pooled = pooled;
        Direct = direct;
    }

    /// <summary>The units of work and the reads (and, in the POC, everything else).</summary>
    public NpgsqlDataSource Pooled { get; }

    /// <summary>What keeps a session: Wolverine's background agents.</summary>
    public NpgsqlDataSource Direct { get; }

    public static CapabilityDataSources Create(CapabilityDatabase database)
    {
        var pooled = NpgsqlDataSource.Create(DataSourcePlan.PooledConnectionString(database));
        return DataSourcePlan.LayoutOf(database) switch
        {
            DataSourceLayout.One => new CapabilityDataSources(pooled, pooled),
            _ => new CapabilityDataSources(pooled, NpgsqlDataSource.Create(DataSourcePlan.DirectConnectionString(database))),
        };
    }

    public async ValueTask DisposeAsync()
    {
        await Pooled.DisposeAsync();
        if (!ReferenceEquals(Direct, Pooled))
        {
            await Direct.DisposeAsync();
        }
    }
}
