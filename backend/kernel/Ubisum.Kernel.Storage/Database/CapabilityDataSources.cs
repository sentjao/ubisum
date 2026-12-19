using System.Diagnostics;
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

    /// <summary>
    /// The data source in the section's mode (5.7): the configured password, or the Entra token of the capability's
    /// identity taken at each opening.
    /// </summary>
    public static CapabilityDataSources Create(CapabilityDatabase database, IDatabaseCredentials credentials)
    {
        var builder = new NpgsqlDataSourceBuilder(DataSourcePlan.ConnectionString(database));
        var dataSource = SignedIn(builder, database, credentials).Build();
        return new(dataSource);
    }

    public ValueTask DisposeAsync() => dataSource.DisposeAsync();

    private static NpgsqlDataSourceBuilder SignedIn(
        NpgsqlDataSourceBuilder builder,
        CapabilityDatabase database,
        IDatabaseCredentials credentials) =>
        database.Authentication switch
        {
            DatabaseAuthenticationMode.Password => builder,
            DatabaseAuthenticationMode.EntraToken =>
                new EntraTokenPassword(credentials.For(database.ClientId!)).ProvideTo(builder),
            _ => throw new UnreachableException(),
        };
}
