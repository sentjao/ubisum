using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The tests that read the process's exit code (the author, 19.12: in-process, through <see cref="Environment.ExitCode"/>):
/// one collection, never run beside another test, the code reset before and after each. The runner's own exit code is
/// its entry point's return value, which the runtime takes over <see cref="Environment.ExitCode"/>.
/// </summary>
[CollectionDefinition(DisableParallelization = true)]
public sealed class ExitCodeCollection;

/// <summary>
/// How a host's lease ends the process (Kernel spec 4.11, the lease, item 6; the author, 19.12): the lost lease with 75,
/// a failed lease's task with 70 and a <c>Critical</c> line, the ordinary stop with 0 and every lock released; and the
/// capability's gate at each of the three ends (plan row 1.13).
/// </summary>
[Collection(typeof(ExitCodeCollection))]
public sealed class CapabilityLeasesExitTests : IDisposable
{
    private readonly PostgreSqlServer _server;

    public CapabilityLeasesExitTests(PostgreSqlServer server)
    {
        _server = server;
        Environment.ExitCode = 0;
    }

    public void Dispose() => Environment.ExitCode = 0;

    [Fact]
    public async Task The_lost_lease_stops_the_host_with_75()
    {
        var database = await _server.CreateCapabilityAsync("lost-lease");
        await using var host = TestHost.Of<LostLease>(_server, Stamps.Own);
        var gate = host.GateOf<ILostLeaseStore>();
        var openAtStopApplication = host.AtStopApplication(() => gate.IsOpen);
        await host.StartAsync();
        await gate.WaitAsync(TestContext.Current.CancellationToken).Bounded();
        Assert.True(gate.IsOpen);

        await database.TerminateSessionsAsync();
        await host.WaitForShutdownAsync();

        Assert.Equal(ExitCodes.LeaseLost, Environment.ExitCode);
        Assert.Contains(host.Log.Lines, line => line is { EventId: 4121, Level: LogLevel.Error });
        Assert.Contains(host.Log.Lines, line => line is { EventId: 4310, Level: LogLevel.Information });
        Assert.False(openAtStopApplication());   // closed before the stop is asked, so before any service's
        await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => gate.WaitAsync(TestContext.Current.CancellationToken).Bounded());
    }

    [Fact]
    public async Task A_failed_post_lease_step_stops_the_host_with_70_and_its_generation_stays_Activating()
    {
        var database = await _server.CreateCapabilityAsync("failing-step");
        await using var host = TestHost.Of<FailingStep>(
            _server,
            Stamps.Own,
            before: builder => builder.Services.AddSingleton<IExclusiveMigrationSteps<FailingStep>, FailingSteps<FailingStep>>());
        var gate = host.GateOf<IFailingStepStore>();
        var openAtStopApplication = host.AtStopApplication(() => gate.IsOpen);
        var reader = gate.WaitAsync(TestContext.Current.CancellationToken);
        await host.StartAsync();

        await host.WaitForShutdownAsync();

        Assert.Equal(ExitCodes.Failed, Environment.ExitCode);
        Assert.False(openAtStopApplication());
        await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => reader.Bounded());   // never opened
        var critical = Assert.Single(host.Log.Lines, line => line.Level == LogLevel.Critical);
        Assert.Equal(4311, critical.EventId);
        Assert.Contains("failing-step", critical.Text, StringComparison.Ordinal);
        Assert.IsType<InvalidOperationException>(critical.Exception);
        Assert.Equal("Activating", await database.StateOfAsync(Stamps.Own));
    }

    [Fact]
    public async Task The_ordinary_stop_releases_the_lease_and_its_connection_and_exits_with_0()
    {
        var database = await _server.CreateCapabilityAsync("ordinary-stop");
        StopProbe? probe = null;
        await using var host = TestHost.Of<OrdinaryStop>(
            _server,
            Stamps.Own,
            before: builder => builder.Services.AddHostedService(services =>
                probe = new StopProbe(database, services.GetRequiredService<ICapabilityAdmission<IOrdinaryStopStore>>())));
        await host.StartAsync();
        await host.GateOf<IOrdinaryStopStore>().WaitAsync(TestContext.Current.CancellationToken).Bounded();

        await host.StopAsync();

        Assert.False(probe!.IsOpenAtStop);
        Assert.True(probe.MayReadAtStop);   // the work begun still reads: the lease is still held
        Assert.Equal(["ShareLock"], probe.LocksAtStop);
        Assert.Equal(0, Environment.ExitCode);
        Assert.Empty(await database.AdvisoryLocksAsync());
        await database.WaitUntilNoSessionAsync();
        Assert.DoesNotContain(host.Log.Lines, line => line.Level >= LogLevel.Error);
    }
}
