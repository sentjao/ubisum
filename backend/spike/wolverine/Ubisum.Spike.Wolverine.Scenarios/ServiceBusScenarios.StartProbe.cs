using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Spike.Wolverine.Capabilities;
using Wolverine.Runtime;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 59, step 2 - the start probe through the bus (Kernel spec 4.7 item 9; BE-12): each capability's probe through
/// its outbox, in its own database, to its own probe queue, taken by the Kernel's handler of whichever process listens,
/// its receipt a row in the capability's database - in the hot standby, the gates closed; its listener on the allowlist
/// and only during the process's own start.
/// </summary>
public sealed partial class ServiceBusScenarios
{
    private static readonly TimeSpan ProbeWindow = TimeSpan.FromSeconds(30);

    /// <summary>
    /// A cold start: both capabilities ready by their own probes with the gates closed - no business message handled, the
    /// business listeners paused, the probe listeners paused once back, the receipts deleted.
    /// </summary>
    [Fact]
    public async Task EachCapabilityIsReadyByItsOwnProbeThroughTheBusWithItsGateClosed()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        var bus = serviceBus.NewBus();
        using var host = await StartWithProbesAsync(databases, logs, bus);
        var probes = host.Services.GetRequiredService<StartProbes>();

        var incident = await probes.Incident.Done;
        var evidence = await probes.Evidence.Done;
        output.WriteLine($"ready by the probe: Incident in {incident?.TotalMilliseconds:0} ms, Evidence in {evidence?.TotalMilliseconds:0} ms");
        await Task.Delay(TimeSpan.FromSeconds(1), CancellationToken.None);

        var runtime = host.Services.GetRequiredService<IWolverineRuntime>();
        foreach (var capability in new[] { "incident", "evidence" })
        {
            output.WriteLine($"{capability}'s probe listener after readiness: {runtime.Endpoints.FindListenerCircuit(bus.ProbeQueue(capability))?.Status}");
        }

        await DumpAsync(databases, "after readiness");
        Assert.NotNull(incident);
        Assert.NotNull(evidence);
        Assert.All(host.Services.GetRequiredService<Gates>().All, gate => Assert.False(gate.IsOpen));
        Assert.Empty(logs.Incident.Handled);
        Assert.Empty(logs.Evidence.Handled);
        Assert.Equal(0, await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM kernel.kernel_start_probes"));
        Assert.Equal(0, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM kernel.kernel_start_probes"));
        Assert.All(
            new[] { "incident", "evidence" },
            capability => Assert.NotEqual(ListeningStatus.Accepting, runtime.Endpoints.FindListenerCircuit(bus.ProbeQueue(capability))!.Status));
    }

    /// <summary>
    /// Two replicas starting at once on the same databases and queues: either may take the other's probe; each becomes ready
    /// by its own probe's receipt, whoever took it (4.7 item 9: "a receipt, not a flag set by the handler").
    /// </summary>
    [Fact]
    public async Task TwoReplicasStartingAtOnceEachBecomeReadyByItsOwnProbeWhoeverTookIt()
    {
        var databases = await NewDatabasesAsync();
        var bus = serviceBus.NewBus();
        var logs = new CapabilityLogs(TimeProvider.System);
        using var a = CapabilitiesHost.Build(databases, logs, bus, probeWindow: ProbeWindow);
        using var b = CapabilitiesHost.Build(databases, logs, bus, probeWindow: ProbeWindow);
        await Task.WhenAll(a.StartAsync(CancellationToken.None), b.StartAsync(CancellationToken.None));

        var (aProbes, bProbes) = (a.Services.GetRequiredService<StartProbes>(), b.Services.GetRequiredService<StartProbes>());
        var ready = await Task.WhenAll(aProbes.Incident.Done, aProbes.Evidence.Done, bProbes.Incident.Done, bProbes.Evidence.Done);
        output.WriteLine($"ready: A Incident {ready[0]?.TotalMilliseconds:0} ms, A Evidence {ready[1]?.TotalMilliseconds:0} ms, B Incident {ready[2]?.TotalMilliseconds:0} ms, B Evidence {ready[3]?.TotalMilliseconds:0} ms");

        var (aTook, bTook) = (a.Services.GetRequiredService<HandledProbes>().Ids, b.Services.GetRequiredService<HandledProbes>().Ids);
        foreach (var (owner, probe) in new[] { ("A", aProbes.Incident), ("A", aProbes.Evidence), ("B", bProbes.Incident), ("B", bProbes.Evidence) })
        {
            var by = aTook.Contains(probe.Id) ? "A" : bTook.Contains(probe.Id) ? "B" : "nobody";
            output.WriteLine($"{owner}'s {probe.Capability} probe taken by {by}");
        }

        Assert.All(ready, took => Assert.NotNull(took));
    }

    /// <summary>
    /// A probe queue nobody serves (a lost listener; Evidence's here): Evidence never ready within the window - visible,
    /// a Critical line - while Incident is ready; nothing else waits on it.
    /// </summary>
    [Fact]
    public async Task ACapabilityWhoseProbeQueueNobodyServesIsNeverReady()
    {
        var databases = await NewDatabasesAsync();
        var bus = serviceBus.NewBus();
        var recorder = new LogRecorder("A", Microsoft.Extensions.Logging.LogLevel.Debug);
        using var host = CapabilitiesHost.Build(
            databases,
            new CapabilityLogs(TimeProvider.System),
            bus,
            recorder,
            probeWindow: TimeSpan.FromSeconds(10),
            withoutProbeListener: "evidence",
            minimumLogLevel: Microsoft.Extensions.Logging.LogLevel.Debug);
        await host.StartAsync(CancellationToken.None);
        var probes = host.Services.GetRequiredService<StartProbes>();

        var incident = await probes.Incident.Done;
        var evidence = await probes.Evidence.Done;
        output.WriteLine($"Incident ready in {incident?.TotalMilliseconds:0} ms; Evidence {(evidence is null ? "not ready within 10 s" : $"ready in {evidence.Value.TotalMilliseconds:0} ms")}");
        foreach (var line in recorder.Lines.Where(line =>
                     line.Level is Microsoft.Extensions.Logging.LogLevel.Warning or Microsoft.Extensions.Logging.LogLevel.Error or Microsoft.Extensions.Logging.LogLevel.Critical
                     || line.Text.Contains("probe", StringComparison.OrdinalIgnoreCase)
                     || line.Category.Contains("AzureServiceBus", StringComparison.Ordinal)).Take(120))
        {
            output.WriteLine($"{line.At:HH:mm:ss.fff} {line.Level} {line.Category}: {line.Text}");
        }

        foreach (var capability in new[] { "incident", "evidence" })
        {
            await using var client = new Azure.Messaging.ServiceBus.ServiceBusClient(serviceBus.ConnectionString);
            await using var receiver = client.CreateReceiver(bus.ProbeQueueName(capability));
            var waiting = await receiver.PeekMessagesAsync(10, cancellationToken: CancellationToken.None);
            output.WriteLine($"{capability}'s probe queue: {waiting.Count} message(s) waiting");
        }

        await DumpAsync(databases, "at the end");

        Assert.NotNull(incident);
        Assert.Null(evidence);
    }

    private async Task<IHost> StartWithProbesAsync(CapabilitiesHost.Databases databases, CapabilityLogs logs, CapabilitiesHost.ServiceBus bus)
    {
        var host = CapabilitiesHost.Build(databases, logs, bus, probeWindow: ProbeWindow);
        await host.StartAsync(CancellationToken.None);
        return host;
    }
}
