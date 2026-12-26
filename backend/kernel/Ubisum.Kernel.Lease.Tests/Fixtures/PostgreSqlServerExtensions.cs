using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

internal static class PostgreSqlServerExtensions
{
    /// <summary>A capability of the test's own, under a name no other test has.</summary>
    public static async Task<TestCapability> CreateCapabilityAsync(this PostgreSqlServer server)
    {
        var name = $"cap-{Guid.NewGuid():N}"[..20];   // a hyphen, as in a capability's name
        return new TestCapability(server, await server.CreateCapabilityAsync(name));
    }
}
