using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>The Kernel's own test grains keep the grains' rules, as a capability's do (Kernel spec 7.4).</summary>
public sealed class GrainRulesTests
{
    [Fact]
    public void Every_grain_method_takes_one_message() => GrainRules.Check(typeof(IDoorGrain).Assembly);
}
