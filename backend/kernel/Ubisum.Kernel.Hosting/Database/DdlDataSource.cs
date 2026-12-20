using System.Diagnostics;
using Npgsql;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The capability's database under its DDL role (Kernel spec 5.7, 11.1; row 1.12b, point 1; the author, 20.12):
/// unpooled — it is opened at the start step and again in post-lease step 0, which for a hot standby may come hours
/// later — and in the EntraToken mode the DDL identity's token taken at each opening, by Storage's
/// <see cref="EntraTokenPassword"/>. Its connections carry the process's identity as their Application Name (5.9 item
/// 5); the reaper never ends them, since it ends only its own role's sessions. The token is never logged.
/// </summary>
internal static class DdlDataSource
{
    /// <summary>The DDL role's connection string, unpooled; in the EntraToken mode without a password.</summary>
    public static string ConnectionString(CapabilityDdlDatabase ddl, ProcessIdentity identity) =>
        new NpgsqlConnectionStringBuilder
        {
            Host = ddl.Runtime.Server,
            Port = ddl.Runtime.Port,
            Database = ddl.Runtime.DatabaseName,
            Username = ddl.Role.Name,
            Password = ddl.Password,
            ApplicationName = identity.Value,
            Pooling = false,
        }.ConnectionString;

    /// <summary>The data source in the section's mode. The caller owns it and disposes it.</summary>
    public static NpgsqlDataSource Create(
        CapabilityDdlDatabase ddl,
        ProcessIdentity identity,
        IDatabaseCredentials credentials)
    {
        var builder = new NpgsqlDataSourceBuilder(ConnectionString(ddl, identity));
        return SignedIn(builder, ddl, credentials).Build();
    }

    private static NpgsqlDataSourceBuilder SignedIn(
        NpgsqlDataSourceBuilder builder,
        CapabilityDdlDatabase ddl,
        IDatabaseCredentials credentials) =>
        ddl.Authentication switch
        {
            DatabaseAuthenticationMode.Password => builder,
            DatabaseAuthenticationMode.EntraToken => new EntraTokenPassword(credentials.For(ddl.ClientId!)).ProvideTo(builder),
            _ => throw new UnreachableException(),
        };
}
