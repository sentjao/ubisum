using Ubisum.Kernel.Testing;

namespace Ubisum.Core.Host.Tests;

/// <summary>
/// The Kernel's architecture rules over the Core and all of its capabilities (Kernel spec 7.4).
/// <see cref="GrainRules"/> joins them with the first grain (plan row 1.24): it refuses an assembly without one.
/// </summary>
public sealed class ArchitectureTests
{
    [Fact]
    public void Only_the_relays_reach_a_grain_and_the_host_writes_their_lines() =>
        RelayRules.Check(typeof(Program).Assembly);
}
