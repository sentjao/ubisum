using Marten;
using Microsoft.Extensions.DependencyInjection;
using Ubisum.Spike.Wolverine.Capabilities;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 3 - several capabilities in one process, each with its own database: whether a generic Kernel marker
/// type works for their Marten stores (spike 13). The two capabilities' messages are the Azure Service Bus scenarios'
/// (<see cref="ServiceBusScenarios"/>); step 3's durable local queue between capabilities - X's message to Y written by
/// X's transaction into X's database - was the reason for the bus (30.11) and left with it (01.12).
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class CapabilityScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    /// <summary>
    /// The Kernel's generic marker for two capabilities' stores - Marten 9.58.0 refuses the second (its class per marker
    /// is named after <c>Type.Name</c>, the same <c>ICapabilityStore`1</c> for both). The day this scenario fails,
    /// Marten accepts it and the generic marker can be the Kernel's alone.
    /// </summary>
    [Fact]
    public void TheKernelsGenericMarkerForASecondCapabilitysStoreIsRefusedByMarten()
    {
        var services = new ServiceCollection();
        services.AddLogging();
        var databases = CapabilitiesHost.Databases.On(database.ConnectionString, "generic");
        services.AddMartenStore<ICapabilityStore<GenericFirst>>((StoreOptions options) => options.Connection(databases.Incident));
        services.AddMartenStore<ICapabilityStore<GenericSecond>>((StoreOptions options) => options.Connection(databases.Evidence));
        using var provider = services.BuildServiceProvider();

        Assert.NotNull(provider.GetRequiredService<ICapabilityStore<GenericFirst>>());
        var refused = Assert.Throws<ArgumentException>(() => provider.GetRequiredService<ICapabilityStore<GenericSecond>>());
        output.WriteLine($"the second store refused: {refused.Message}");
        Assert.Contains("Duplicate type name", refused.Message);
    }

    public sealed class GenericFirst;

    public sealed class GenericSecond;
}
