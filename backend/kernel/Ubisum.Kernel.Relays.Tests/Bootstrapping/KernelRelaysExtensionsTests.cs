using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>The host's one line, and what it refuses before a single call (Kernel spec 1.10).</summary>
public sealed class KernelRelaysExtensionsTests
{
    /// <summary>
    /// With its lease service in place, and a capability without grains added first: the refusal comes before any lease is
    /// opened, since the databases are nowhere and opening one would fail otherwise.
    /// </summary>
    [Fact]
    public async Task A_host_without_the_line_does_not_start_and_names_it()
    {
        await using var app = WebHosts.Builder().With<Notices>().With<Doors>().With<Windows>().Build();

        var refused = await Assert.ThrowsAsync<StartRefusedException>(() => app.StartAsync(TestContext.Current.CancellationToken));

        Assert.Equal(
            "The host has a capability with grains and does not map its routes: add app.MapKernelRelays() to Program.cs (Kernel spec 1.10)",
            refused.Message);
    }

    [Fact]
    public async Task The_line_is_refused_a_second_time()
    {
        await using var app = WebHosts.Builder().With<Doors>().Build();
        app.MapKernelRelays();

        var refused = Assert.Throws<InvalidOperationException>(() => app.MapKernelRelays());

        Assert.Equal("app.MapKernelRelays() is called twice: a host maps its relays once (Kernel spec 1.10)", refused.Message);
    }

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
