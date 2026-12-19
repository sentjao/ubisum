using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Npgsql;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// A host's capabilities, added in its <c>Program.cs</c> (Kernel spec 1.9), over a host builder's services: nothing
/// opens a connection.
/// </summary>
public sealed class CapabilityHostingExtensionsTests
{
    [Fact]
    public async Task The_store_is_registered_from_the_capabilitys_section()
    {
        var builder = BuilderWith(DatabaseSection("device_connectivity", server: "db.test"));

        builder.AddCapability<DeviceConnectivity>();

        await using var provider = builder.Services.BuildServiceProvider();
        var dataSources = provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(IDeviceConnectivityStore));
        var connection = new NpgsqlConnectionStringBuilder(dataSources.Pooled.ConnectionString);
        Assert.Equal("db.test", connection.Host);
        Assert.Equal("ubisum_device_connectivity", connection.Database);
        Assert.Equal("id_device_connectivity", connection.Username);
    }

    [Fact]
    public async Task The_host_lists_its_capabilities()
    {
        var builder = BuilderWith([.. DatabaseSection("device_connectivity"), .. DatabaseSection("incident")]);

        builder
            .AddCapability<DeviceConnectivity>()
            .AddCapability<Incident>();

        await using var provider = builder.Services.BuildServiceProvider();
        Assert.Equal(
            [typeof(DeviceConnectivity), typeof(Incident)],
            provider.GetServices<Capability>().Select(capability => capability.GetType()));
    }

    [Fact]
    public void A_refused_capability_throws_and_adds_nothing()
    {
        var builder = BuilderWith(DatabaseSection("incident"));
        builder.AddCapability<Incident>();
        var registrations = builder.Services.Count;

        var refused = Assert.Throws<InvalidOperationException>(() => builder.AddCapability<SecondIncident>());

        Assert.StartsWith(
            "The capabilities Incident and SecondIncident have one name",
            refused.Message,
            StringComparison.Ordinal);
        Assert.Equal(registrations, builder.Services.Count);
    }

    [Fact]
    public void A_missing_section_is_refused_with_its_path()
    {
        var builder = BuilderWith();

        var refused = Assert.Throws<InvalidDatabaseSettingsException>(() => builder.AddCapability<DeviceConnectivity>());

        Assert.Equal("The database section Capabilities:device_connectivity:Database has no Server", refused.Message);
    }

    private static HostApplicationBuilder BuilderWith(params (string Key, string Value)[] settings)
    {
        var builder = Host.CreateEmptyApplicationBuilder(new HostApplicationBuilderSettings());
        builder.Configuration.AddInMemoryCollection(
            settings.Select(setting => KeyValuePair.Create<string, string?>(setting.Key, setting.Value)));
        return builder;
    }

    /// <summary>A usable database section in the Password mode, as the environment's variables would give it.</summary>
    private static (string Key, string Value)[] DatabaseSection(string key, string server = "localhost") =>
    [
        ($"Capabilities:{key}:Database:Server", server),
        ($"Capabilities:{key}:Database:Authentication", "Password"),
        ($"Capabilities:{key}:Database:Password", "secret"),
    ];
}
