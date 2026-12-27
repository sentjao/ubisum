using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A host lists its capabilities explicitly in its <c>Program.cs</c> (Kernel spec 1.9): a package's registration method,
/// 1.7's composition-root exception.
/// <code>
/// builder.AddCapability&lt;DeviceConnectivity&gt;();
/// builder.AddCapability&lt;Incident&gt;();
/// </code>
/// </summary>
public static class CapabilityHostingExtensions
{
    /// <summary>
    /// Makes the capability, which only declares, and registers its store from its database section
    /// (<c>Capabilities:&lt;key&gt;:Database</c>) and its storage map (5.4), its runner steps (4.3), itself as a
    /// singleton <see cref="Capability"/>, its gate as
    /// <see cref="ICapabilityAdmission{TStore}"/> (1.13), and its lease, start's migration and post-lease steps — the DDL
    /// identity's credential from the section's <c>Ddl</c> (1.12b, the author, 20.12); its steps found by its type
    /// (1.12c). The first capability also registers the host's one lease service, reads the process's generation from the
    /// host's configuration (Kernel spec 4.11; the author, 19.12) and registers <c>/ready</c>'s check, which the host opens
    /// by <see cref="KernelProbesExtensions.MapKernelProbes"/> (10.4). Everything is refused here, at registration, before
    /// anything is added or runs: the same capability added twice and two capabilities of one name by
    /// <see cref="InvalidOperationException"/>; a generation that cannot be read by
    /// <see cref="InvalidGenerationSettingsException"/>, naming the key; a section that cannot be used and a name that
    /// is not a capability's, by Storage, with the section's path; a <c>Ddl</c> sub-section that cannot be used by
    /// Storage's <see cref="InvalidDatabaseSettingsException"/>, naming its key; a table that cannot be declared by the
    /// storage map's <see cref="ArgumentException"/>, naming the table.
    /// </summary>
    /// <typeparam name="TCapability">The capability: <c>Incident</c>.</typeparam>
    /// <param name="builder">The host's builder: <c>HostApplicationBuilder</c> or <c>WebApplicationBuilder</c>.</param>
    public static IHostApplicationBuilder AddCapability<TCapability>(this IHostApplicationBuilder builder)
        where TCapability : Capability, new()
    {
        ArgumentNullException.ThrowIfNull(builder);
        var capability = new TCapability();
        ThrowIfRefused(builder.Services, capability);
        var process = ReadProcessOnce(builder);

        var section = builder.Configuration.GetSection(CapabilitySection.DatabasePath(capability.Name));
        var database = DatabaseSettings.Read(capability.Name, section);
        var ddl = DdlSettings.Read(database, section);
        capability.AddStore(builder.Services, section);
        var admission = capability.AddAdmission(builder.Services);
        builder.Services.AddSingleton<Capability>(capability);
        builder.Services.AddSingleton(services => new LeasedCapability<TCapability>(capability.Name, database, ddl, capability.StoreIn(services)));
        builder.Services.AddSingleton(services => new HostedCapability(
            services.GetRequiredService<LeasedCapability<TCapability>>(),
            services.GetRequiredService<IExclusiveMigrationSteps<TCapability>>(),
            admission));
        AddHostServicesOnce(builder.Services, process);
        return builder;
    }

    private static void ThrowIfRefused(IServiceCollection services, Capability capability)
    {
        var refusal = HostCapabilities.FindRefusal(Added(services), capability);
        if (refusal is not null)
        {
            throw new InvalidOperationException(refusal);
        }
    }

    /// <summary>The capabilities added so far: each is registered as its instance.</summary>
    private static IEnumerable<Capability> Added(IServiceCollection services) =>
        services
            .Where(descriptor => descriptor.ServiceType == typeof(Capability))
            .Select(descriptor => descriptor.ImplementationInstance)
            .OfType<Capability>();

    /// <summary>The process read at the first capability, its start number drawn there; the same one after.</summary>
    private static HostProcess ReadProcessOnce(IHostApplicationBuilder builder) =>
        builder.Services
            .Where(descriptor => descriptor.ServiceType == typeof(HostProcess))
            .Select(descriptor => descriptor.ImplementationInstance)
            .OfType<HostProcess>()
            .SingleOrDefault()
        ?? HostProcess.Read(builder.Configuration, Environment.MachineName, DrawStartNumber());

    /// <summary>Eight hex digits at random (4.11, the reaper, item 4).</summary>
    private static uint DrawStartNumber() => (uint)Random.Shared.NextInt64(1L << 32);

    /// <summary>
    /// What a host has once, with its first capability, whose mark is the registered process: the one lease service over
    /// every capability, every capability's post-lease steps by one open-generic registration, and <c>/ready</c>'s check.
    /// A test registers one capability's own steps by a closed <see cref="IExclusiveMigrationSteps{TCapability}"/>, before
    /// or after: it wins over the open generic.
    /// </summary>
    private static void AddHostServicesOnce(IServiceCollection services, HostProcess process)
    {
        if (services.Any(descriptor => descriptor.ServiceType == typeof(HostProcess)))
        {
            return;
        }

        services.AddSingleton(process);
        services.AddSingleton(typeof(IExclusiveMigrationSteps<>), typeof(ExclusiveMigrationSteps<>));
        services.AddHostedService<CapabilityLeases>();
        services.AddReadinessCheck();
    }
}
