namespace Ubisum.Kernel.Relays.Tests;

/// <summary>The host's one line, and what it refuses before a single call (Kernel spec 1.10).</summary>
public sealed class KernelRelaysExtensionsTests
{
    [Fact]
    public async Task The_line_is_refused_in_a_host_without_grains()
    {
        await using var app = WebHosts.Builder().With<Notices>().Build();

        var refused = Assert.Throws<InvalidOperationException>(() => app.MapKernelRelays());

        Assert.Equal(
            "app.MapKernelRelays() in a host without a capability with grains: there is nothing to map (Kernel spec 1.10)",
            refused.Message);
    }

    [Fact]
    public async Task A_link_that_breaks_a_rule_is_refused_over_all_the_capabilities()
    {
        await using var app = WebHosts.Builder().With<Doors>().With<Gates>().Build();

        var refused = Assert.Throws<InvalidOperationException>(() => app.MapKernelRelays());

        Assert.StartsWith("Two links have one path, \"/doors/report\", in doors and gates", refused.Message, StringComparison.Ordinal);
    }
}
