using System.Reflection;
using ArchUnitNET.Loader;
using ArchUnitNET.xUnitV3;
using Orleans;
using static ArchUnitNET.Fluent.ArchRuleDefinition;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// The architecture rules of a host's relays (Kernel spec 1.10; 1.11, rule 2; the author, 24.12). A host's test calls them
/// in one line: <c>RelayRules.Check(typeof(Program).Assembly)</c>.
/// </summary>
public static class RelayRules
{
    private const string _relays = "Ubisum.Kernel.Relays";

    private const string _onlyRelays =
        $"only {_relays} reaches a grain (Kernel spec 1.11, rule 2). Declare a link in RelayMap instead";

    /// <summary>Orleans' two ways to a grain.</summary>
    private static readonly System.Type[] _factories = [typeof(IGrainFactory), typeof(IClusterClient)];

    /// <summary>
    /// Two rules over the host and every <c>Ubisum.*</c> assembly it references, found here and not listed by the test:
    /// nobody but the relays mentions Orleans' grain factory, and a host that has a capability with grains registers how
    /// their calls travel and maps their routes, each exactly once.
    /// </summary>
    /// <param name="host">The host's assembly, the one with <c>Program.cs</c>.</param>
    public static void Check(Assembly host)
    {
        Assert.True(
            host.EntryPoint is not null,
            $"{host.GetName().Name} is not a host: it has no entry point. Pass typeof(Program).Assembly.");

        var ours = OurAssembliesFrom(host);
        NoTypeReachesAGrain(ours);
        NoAssemblyMentionsTheFactory(ours);
        HostWithGrainsWritesItsLines(host, ours);
    }

    /// <summary>
    /// The types by their full names: <c>typeof</c> would make ArchUnitNET throw on clean code, where nobody mentions them.
    /// </summary>
    private static void NoTypeReachesAGrain(IReadOnlyCollection<Assembly> ours)
    {
        var code = new ArchLoader().LoadAssemblies([.. ours]).Build();

        Types()
            .Should()
            .NotDependOnAnyTypesThat()
            .HaveFullName(typeof(IGrainFactory).FullName!)
            .AndShould()
            .NotDependOnAnyTypesThat()
            .HaveFullName(typeof(IClusterClient).FullName!)
            .Because(_onlyRelays)
            .Check(code);
    }

    /// <summary>
    /// The same rule for what ArchUnitNET does not see: a <c>Program.cs</c> of top-level statements, and
    /// <c>Grain.GrainFactory</c> only read. It names the assembly, not the class, so it comes second.
    /// </summary>
    private static void NoAssemblyMentionsTheFactory(IReadOnlyCollection<Assembly> ours)
    {
        foreach (var assembly in ours)
        {
            foreach (var type in _factories)
            {
                Assert.False(
                    CompiledCode.Mentions(assembly, type.Namespace!, type.Name),
                    $"{assembly.GetName().Name} mentions {type.Name} (in Program.cs?), but {_onlyRelays}.");
            }
        }
    }

    /// <summary>
    /// A forgotten line fails nothing at the start, and the host says it is ready. Without the first, every call of a grain
    /// fails on its body; without the second, every internal call is answered 404.
    /// </summary>
    private static void HostWithGrainsWritesItsLines(Assembly host, IReadOnlyCollection<Assembly> ours)
    {
        if (!ours.Any(assembly => CompiledCode.Mentions(assembly, _relays, "GrainCapability`1")))
        {
            return;
        }

        HostCallsOnce(host, "AddGrainCalls", "builder.Services.AddGrainCalls() exactly once (Kernel spec 2.8)");
        HostCallsOnce(host, "MapKernelRelays", "app.MapKernelRelays() exactly once (Kernel spec 1.10)");
    }

    private static void HostCallsOnce(Assembly host, string method, string rule)
    {
        var calls = CompiledCode.CallsIn(host, method);
        Assert.True(
            calls == 1,
            $"{host.GetName().Name} has a capability with grains, so its own code calls {rule}. Calls found: {calls}.");
    }

    /// <summary>The host and, through its references, every assembly of ours but the relays: a new one is never forgotten.</summary>
    private static IReadOnlyCollection<Assembly> OurAssembliesFrom(Assembly host)
    {
        var found = new HashSet<Assembly>();
        Visit(host, found);
        return found;
    }

    private static void Visit(Assembly assembly, HashSet<Assembly> found)
    {
        if (!found.Add(assembly))
        {
            return;
        }

        assembly
            .GetReferencedAssemblies()
            .Where(IsUbisumAssembly)
            .Where(name => name.Name != _relays)
            .Select(Assembly.Load)
            .ToList()
            .ForEach(next => Visit(next, found));
    }

    private static bool IsUbisumAssembly(AssemblyName name) =>
        name.Name!.StartsWith("Ubisum.", StringComparison.Ordinal);
}
