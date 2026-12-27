using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Diagnostics.HealthChecks;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Options;
using Npgsql;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Runners;
using Ubisum.Kernel.Storage;
using static Ubisum.Kernel.Hosting.Tests.HostSettings;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// A host's capabilities, added in its <c>Program.cs</c> (Kernel spec 1.9), over a host builder's services: nothing
/// opens a connection. The process's generation is in every builder's configuration, as Azure's variables give it.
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
    public async Task A_table_the_capability_declares_gets_its_writer()
    {
        var builder = BuilderWith(DatabaseSection("visits"));

        builder.AddCapability<Visits>();

        await using var provider = builder.Services.BuildServiceProvider();
        Assert.NotNull(provider.GetService<ITableWriter<VisitRow>>());
    }

    /// <summary>By this one line: a line of its own could be forgotten.</summary>
    [Fact]
    public async Task The_capabilitys_input_runner_is_ready_to_use()
    {
        var builder = BuilderWith(DatabaseSection("visits"));

        builder.AddCapability<Visits>();

        await using var provider = builder.Services.BuildServiceProvider();
        Assert.NotNull(provider.GetService<InputRunner<IVisitsStore>>());
    }

    [Fact]
    public void A_table_that_cannot_be_declared_is_refused_and_adds_nothing()
    {
        var builder = BuilderWith(DatabaseSection("keyless"));
        var registrations = builder.Services.Count;

        var refused = Assert.Throws<ArgumentException>(() => builder.AddCapability<Keyless>());

        Assert.StartsWith("The table visits has no KeyColumn", refused.Message, StringComparison.Ordinal);
        Assert.Equal(registrations, builder.Services.Count);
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

    [Fact]
    public async Task The_host_runs_one_lease_service_for_every_capability_and_reads_its_process_once()
    {
        var builder = BuilderWith([.. DatabaseSection("device_connectivity"), .. DatabaseSection("incident")]);

        builder
            .AddCapability<DeviceConnectivity>()
            .AddCapability<Incident>();

        Assert.Single(builder.Services, descriptor => descriptor.ImplementationType == typeof(CapabilityLeases));
        var process = Assert.Single(builder.Services, descriptor => descriptor.ServiceType == typeof(HostProcess));
        Assert.Equal(
            new OwnGeneration(GenerationStamp.Parse(Stamp), "core--g1", "core--g1", "1.0.0"),
            ((HostProcess)process.ImplementationInstance!).Generation);
        await using var provider = builder.Services.BuildServiceProvider();
        Assert.Equal(
            ["device-connectivity", "incident"],
            provider.GetServices<HostedCapability>().Select(capability => capability.Name));
    }

    [Fact]
    public async Task The_DDL_role_signs_in_with_the_Ddl_sub_section_and_the_runtimes_server()
    {
        var builder = BuilderWith(DatabaseSection("incident", server: "db.test"));

        builder.AddCapability<Incident>();

        await using var provider = builder.Services.BuildServiceProvider();
        var capability = Assert.Single(provider.GetServices<HostedCapability>()).Capability;
        Assert.Equal("Capabilities:incident:Database:Ddl", capability.Ddl.Path);
        Assert.Equal("ddl-secret", capability.Ddl.Password);
        Assert.Equal("id_incident_ddl", capability.Ddl.Role.Name);
        Assert.Equal("db.test", capability.Ddl.Runtime.Server);
        Assert.Same(provider.GetRequiredService<IIncidentStore>(), capability.Store);
    }

    [Fact]
    public void A_Ddl_sub_section_that_cannot_be_used_is_refused_naming_its_key_and_adds_nothing()
    {
        var builder = BuilderWith(DatabaseSection("incident"));
        builder.Configuration["Capabilities:incident:Database:Ddl:Password"] = null;
        var registrations = builder.Services.Count;

        var refused = Assert.Throws<InvalidDatabaseSettingsException>(() => builder.AddCapability<Incident>());

        Assert.EndsWith("(Capabilities:incident:Database:Ddl:Password)", refused.Message, StringComparison.Ordinal);
        Assert.Equal(registrations, builder.Services.Count);
    }

    [Fact]
    public void A_missing_generation_is_refused_naming_its_key_and_adds_nothing()
    {
        var builder = BuilderWith(DatabaseSection("incident"));
        builder.Configuration[GenerationSettings.AppVersion] = null;
        var registrations = builder.Services.Count;

        var refused = Assert.Throws<InvalidGenerationSettingsException>(() => builder.AddCapability<Incident>());

        Assert.StartsWith("The process's generation has no KERNEL_APP_VERSION", refused.Message, StringComparison.Ordinal);
        Assert.Equal(registrations, builder.Services.Count);
    }

    [Fact]
    public async Task Each_capability_has_its_own_post_lease_steps_from_one_open_generic_registration()
    {
        var builder = BuilderWith([.. DatabaseSection("device_connectivity"), .. DatabaseSection("incident")]);

        builder
            .AddCapability<DeviceConnectivity>()
            .AddCapability<Incident>();

        Assert.Single(builder.Services, descriptor => descriptor.ServiceType == typeof(IExclusiveMigrationSteps<>));
        await using var provider = builder.Services.BuildServiceProvider();
        var hosted = provider.GetServices<HostedCapability>().ToList();
        Assert.IsType<ExclusiveMigrationSteps<DeviceConnectivity>>(hosted[0].Steps);
        Assert.IsType<ExclusiveMigrationSteps<Incident>>(hosted[1].Steps);
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public async Task A_capabilitys_own_closed_registration_wins_over_the_open_generic_before_or_after_it(bool before)
    {
        var builder = BuilderWith([.. DatabaseSection("device_connectivity"), .. DatabaseSection("incident")]);

        if (before)
        {
            builder.Services.AddSingleton<IExclusiveMigrationSteps<Incident>, FailingSteps<Incident>>();
        }

        builder
            .AddCapability<DeviceConnectivity>()
            .AddCapability<Incident>();
        if (!before)
        {
            builder.Services.AddSingleton<IExclusiveMigrationSteps<Incident>, FailingSteps<Incident>>();
        }

        await using var provider = builder.Services.BuildServiceProvider();
        var hosted = provider.GetServices<HostedCapability>().ToList();
        Assert.IsType<ExclusiveMigrationSteps<DeviceConnectivity>>(hosted[0].Steps);
        Assert.IsType<FailingSteps<Incident>>(hosted[1].Steps);
    }

    [Fact]
    public async Task Each_capability_has_its_own_gate_the_one_its_lease_opens_found_by_its_stores_marker()
    {
        var builder = BuilderWith([.. DatabaseSection("device_connectivity"), .. DatabaseSection("incident")]);

        builder
            .AddCapability<DeviceConnectivity>()
            .AddCapability<Incident>();

        await using var provider = builder.Services.BuildServiceProvider();
        var hosted = provider.GetServices<HostedCapability>().ToList();
        var deviceConnectivity = provider.GetRequiredService<ICapabilityAdmission<IDeviceConnectivityStore>>();
        var incident = provider.GetRequiredService<ICapabilityAdmission<IIncidentStore>>();
        Assert.Same(hosted[0].Admission, deviceConnectivity);
        Assert.Same(hosted[1].Admission, incident);
        hosted[1].Admission.Open(CancellationToken.None);
        Assert.False(deviceConnectivity.IsOpen);
        Assert.True(incident.IsOpen);
    }

    [Fact]
    public async Task The_gate_is_found_only_as_its_capabilitys_interface()
    {
        var builder = BuilderWith(DatabaseSection("incident"));

        builder.AddCapability<Incident>();

        await using var provider = builder.Services.BuildServiceProvider();
        Assert.Null(provider.GetService<ICapabilityAdmission>());        // whose? a host may carry several
        Assert.Null(provider.GetService<CapabilityAdmission>());         // Open and Close are the host's
        Assert.Null(provider.GetService<CapabilityAdmission<IIncidentStore>>());
    }

    [Fact]
    public async Task One_check_tagged_ready_is_registered_however_many_capabilities()
    {
        var builder = BuilderWith([.. DatabaseSection("device_connectivity"), .. DatabaseSection("incident")]);

        builder
            .AddCapability<DeviceConnectivity>()
            .AddCapability<Incident>();

        await using var provider = builder.Services.BuildServiceProvider();
        var checks = provider.GetRequiredService<IOptions<HealthCheckServiceOptions>>().Value.Registrations;
        Assert.Equal(["ready"], Assert.Single(checks).Tags);
    }

    private static HostApplicationBuilder BuilderWith(params (string Key, string Value)[] settings)
    {
        var builder = Host.CreateEmptyApplicationBuilder(new HostApplicationBuilderSettings());
        builder.Configuration.AddInMemoryCollection(HostSettings.With(settings));
        return builder;
    }
}
