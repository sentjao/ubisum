using System.Reflection;
using Xunit.Sdk;

namespace Ubisum.Kernel.Testing.Tests;

/// <summary>
/// The rules of a host's relays (Kernel spec 1.10; 1.11, rule 2), each seen red on a small host that breaks it. The hosts
/// use the real <c>Ubisum.Kernel.Relays</c>, so a renamed type or method, which the rules know by name, fails here.
/// </summary>
public sealed class RelayRulesTests
{
    private const string _mappedOnce = "app.MapKernelRelays(); await app.RunAsync();";

    private const string _doors =
        """
        public interface IDoorsStore : ICapabilityStore { static string ICapabilityStore.Capability => "doors"; }
        public sealed class Doors : GrainCapability<IDoorsStore> { protected override void MapRelays(RelayMap relays) { } }
        """;

    [Fact]
    public void A_host_that_maps_its_relays_once_passes() =>
        RelayRules.Check(Host(_mappedOnce, far: _doors));

    [Fact]
    public void A_host_without_grains_needs_no_line() =>
        RelayRules.Check(Host("app.Run();"));

    [Theory]
    [InlineData("app.Run();", 0)]
    [InlineData("app.MapKernelRelays(); app.MapKernelRelays();", 2)]
    public void A_forgotten_or_a_double_line_fails(string program, int calls) =>
        Assert.EndsWith($"Calls found: {calls}.", FailureOf(Host(program, far: _doors)));

    /// <summary>One host with all of them, for each host costs a second: the rule names every class at once.</summary>
    [Fact]
    public void Every_class_that_reaches_a_grain_is_named_wherever_it_is()
    {
        const string far =
            """
            public interface IDoor : IGrainWithGuidKey;
            class TakesFactory(IGrainFactory grains) { public int Hash() => grains.GetHashCode(); }
            class TakesClient(IClusterClient client) { public int Hash() => client.GetHashCode(); }
            class AsksServices { public void Run(IServiceProvider all) => all.GetRequiredService<IGrainFactory>(); }
            class CallsInAsync : Grain { public async Task Run() { await Task.Yield(); GrainFactory.GetGrain<IDoor>(Guid.Empty); } }
            class CallsInLambda : Grain { public Func<IDoor> Door() => () => GrainFactory.GetGrain<IDoor>(Guid.Empty); }
            """;

        const string inHost = "class InHost(IGrainFactory grains) { public int Hash() => grains.GetHashCode(); }";

        var failure = FailureOf(Host(_mappedOnce + inHost, far: _doors + far));

        Assert.All(
            ["TakesFactory", "TakesClient", "AsksServices", "CallsInAsync", "CallsInLambda", "InHost"],
            name => Assert.Contains(name, failure));
    }

    [Fact]
    public void A_grain_that_only_reads_its_factory_fails() =>
        Assert.Contains(
            ".Far mentions IGrainFactory",
            FailureOf(Host(_mappedOnce, far: _doors + "class Sneaky : Grain { public object Grains => GrainFactory; }")));

    [Theory]
    [InlineData("Func<object> grains = () => app.Services.GetRequiredService<IGrainFactory>();", "IGrainFactory")]
    [InlineData("var client = app.Services.GetService<IClusterClient>(); client?.GetHashCode();", "IClusterClient")]
    public void A_program_that_reaches_a_grain_fails(string line, string type) =>
        Assert.Contains($".Host mentions {type}", FailureOf(Host(_mappedOnce + line, far: _doors)));

    [Fact]
    public void An_assembly_without_an_entry_point_is_refused() =>
        Assert.Contains("is not a host", FailureOf(typeof(RelayRules).Assembly));

    private static Assembly Host(string program, string far = "") =>
        SampleHost.Compile($"var app = WebApplication.CreateBuilder(args).Build(); {program}", far: far);

    private static string FailureOf(Assembly host) =>
        Assert.ThrowsAny<Exception>(() => RelayRules.Check(host)).Message;
}
