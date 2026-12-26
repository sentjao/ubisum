using System.Globalization;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>A marker's capability on the test's server: its database and its database section.</summary>
internal static class PostgreSqlServerExtensions
{
    /// <summary>
    /// The marker's database with the tables <paramref name="tables"/> declares, the storage map's and the Kernel's own
    /// (the processed table, Kernel spec 4.5), from the store as the capability registers it.
    /// </summary>
    public static async Task CreateCapabilityAsync<TStore>(
        this PostgreSqlServer server,
        Action<StoreOptions> tables,
        Action<StorageMap>? storage = null)
        where TStore : class, ICapabilityStore
    {
        var database = await server.CreateCapabilityAsync(TStore.Capability);
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<TStore>(server.Section(), storage ?? (_ => { }))
            .ConfigureMarten<TStore>(tables)
            .BuildServiceProvider();
        await database.CreateTablesAsync(provider.GetRequiredService<TStore>());
    }

    /// <summary>A capability's database section on this server, in the Password mode.</summary>
    public static IConfigurationSection Section(this PostgreSqlServer server) =>
        Sections.Of(
            ("Server", server.Host),
            ("Port", PortOf(server)),
            ("Authentication", "Password"),
            ("Password", PostgreSqlServer.Password));

    /// <summary>
    /// A capability's database section on this server in the EntraToken mode, by default: the token comes from the
    /// test's <see cref="IDatabaseCredentials"/>, which gives <see cref="PostgreSqlServer.Password"/>.
    /// </summary>
    public static IConfigurationSection EntraSection(this PostgreSqlServer server, string clientId) =>
        Sections.Of(("Server", server.Host), ("Port", PortOf(server)), ("ClientId", clientId));

    private static string PortOf(PostgreSqlServer server) =>
        server.Port.ToString(CultureInfo.InvariantCulture);
}
