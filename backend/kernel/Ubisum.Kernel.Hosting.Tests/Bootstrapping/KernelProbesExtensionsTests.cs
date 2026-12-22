using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Diagnostics.HealthChecks;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// <c>/ready</c> and <c>/alive</c> over HTTP (Kernel spec 10.4; plan row 1.15), without a database. That a standby is
/// ready and a failed start never is: <see cref="CapabilityLeasesTests"/>.
/// </summary>
public sealed class KernelProbesExtensionsTests
{
    [Fact]
    public async Task Ready_answers_from_the_hosts_start_to_its_stop_and_alive_throughout()
    {
        ProbedHost? running = null;
        (ProbeAnswer Ready, ProbeAnswer Alive)? beforeStarted = null;
        await using var host = ProbedHost.OfIncident(services => services.AddHostedService(_ => new BeforeStarted(async () =>
            beforeStarted = (await running!.AskAsync("/ready"), await running.AskAsync("/alive")))));
        running = host;

        await host.StartAsync();

        Assert.Equal((ProbeAnswer.No, ProbeAnswer.Yes), beforeStarted);
        Assert.Equal(ProbeAnswer.Yes, await host.AskAsync("/ready"));
        Assert.Equal(ProbeAnswer.Yes, await host.AskAsync("/alive"));

        host.BeginStopping();

        Assert.Equal(ProbeAnswer.No, await host.AskAsync("/ready"));
        Assert.Equal(ProbeAnswer.Yes, await host.AskAsync("/alive"));
    }

    [Theory]
    [InlineData("ready", false)]
    [InlineData("other", true)]
    public async Task Ready_runs_the_checks_of_its_tag_only_and_alive_runs_none(string failingChecksTag, bool ready)
    {
        await using var host = ProbedHost.OfIncident(services => services
            .AddHealthChecks()
            .AddCheck("failing", () => HealthCheckResult.Unhealthy("the test's check"), [failingChecksTag]));

        await host.StartAsync();

        Assert.Equal(ready ? ProbeAnswer.Yes : ProbeAnswer.No, await host.AskAsync("/ready"));
        Assert.Equal(ProbeAnswer.Yes, await host.AskAsync("/alive"));
    }

    [Fact]
    public async Task A_host_without_a_capability_is_refused_at_the_mapping()
    {
        await using var app = ProbedHost.WebBuilder().Build();

        Assert.Throws<InvalidOperationException>(() => app.MapKernelProbes());
    }
}
