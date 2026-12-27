using System.Globalization;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Testing;

namespace Ubisum.Core.Host.Tests;

/// <summary>
/// The Core as its own <c>Program.cs</c> makes it, on the test's server, asked over HTTP in memory: Microsoft's
/// <see cref="WebApplicationFactory{TEntryPoint}"/>. Its settings are those Azure's variables would give.
/// </summary>
internal sealed class CoreHost(PostgreSqlServer server, ILoggerProvider log) : WebApplicationFactory<Program>
{
    private const string _database = "Capabilities:device_connectivity:Database";

    /// <summary>
    /// By <c>UseSetting</c>, not <c>ConfigureAppConfiguration</c>: <c>AddCapability</c> reads its settings at once, and
    /// the latter are added only when <c>Program.cs</c> builds the host.
    /// </summary>
    protected override void ConfigureWebHost(IWebHostBuilder builder)
    {
        foreach (var (key, value) in Generation().Concat(Database()))
        {
            builder.UseSetting(key, value);
        }

        builder.ConfigureLogging(logging => logging.AddProvider(log));
    }

    /// <summary>The process's generation, as our Bicep and the platform set it (Kernel spec 4.11).</summary>
    private static Dictionary<string, string> Generation() =>
        new()
        {
            ["KERNEL_GENERATION"] = "20261226T1200000000000Z",
            ["KERNEL_REVISION"] = "core--g1",
            ["CONTAINER_APP_REVISION"] = "core--g1",
            ["KERNEL_APP_VERSION"] = "1.0.0",
        };

    /// <summary>Device connectivity's database (Kernel spec 5.7), in the Password mode for both roles.</summary>
    private Dictionary<string, string> Database() =>
        new()
        {
            [$"{_database}:Server"] = server.Host,
            [$"{_database}:Port"] = server.Port.ToString(CultureInfo.InvariantCulture),
            [$"{_database}:Authentication"] = "Password",
            [$"{_database}:Password"] = PostgreSqlServer.Password,
            [$"{_database}:Ddl:Password"] = PostgreSqlServer.Password,
        };
}
