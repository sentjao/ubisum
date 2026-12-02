using System.Diagnostics;
using Azure.Messaging.ServiceBus;
using Azure.Messaging.ServiceBus.Administration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Ubisum.Spike.Wolverine.Capabilities;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;
using Wolverine.Runtime;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 59, step 1 - Wolverine's own listeners on Azure Service Bus beside the gate (Kernel spec 4.7 item 9, 4.11;
/// BE-12): which listeners Wolverine builds for a host on the bus, which of them the gate holds, and what becomes of a
/// message a subscription's listener hands to the closed gate. By Wolverine 6.66's code (read 02.12): with system queues
/// on (its default) the transport adds two listeners of its own - <c>wolverine.response.&lt;service&gt;.&lt;node&gt;</c>
/// (request/reply) and <c>wolverine.retries.&lt;service&gt;</c> (one per service: a subscription's requeued or deferred
/// message goes there, not back to its topic) - both buffered in memory; the nodes' control queue stays in the database
/// unless <c>EnableWolverineControlQueues()</c>. A durable listener latched (paused) hands a received message back with
/// its listener's <c>DeferAsync</c> - for a subscription a copy sent to the retries queue - after storing it unowned.
/// </summary>
public sealed partial class ServiceBusScenarios
{
    private const string Service = CapabilitiesHost.ServiceName;

    /// <summary>
    /// Every listener Wolverine runs in the host of two capabilities on the bus, with the gates closed past the start:
    /// its address, role, mode and status - printed for the spec; the gate's own queues asserted paused, every other
    /// listener asserted not held by any gate.
    /// </summary>
    [Fact]
    public async Task TheListenersWolverineRunsBesideTheGates()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        var bus = serviceBus.NewBus();
        using var host = await StartAsync(databases, logs, bus);
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);

        var runtime = host.Services.GetRequiredService<IWolverineRuntime>();
        var gated = host.Services.GetRequiredService<Gates>().All.SelectMany(gate => gate.Queues).ToHashSet();
        var listeners = Listeners(runtime);
        foreach (var listener in listeners)
        {
            output.WriteLine($"listener {listener.Uri} - role {listener.Role}, mode {listener.Mode}, status {listener.Status}, {(gated.Contains(listener.Uri) ? "held by a gate" : "not gated")}");
        }

        output.WriteLine($"the nodes' control endpoint: {runtime.Options.Transports.NodeControlEndpoint?.Uri.ToString() ?? "(none)"}");
        foreach (var queue in await SystemQueuesAsync())
        {
            output.WriteLine($"a system queue in the namespace: {queue}");
        }

        Assert.All(gated, queue => Assert.NotEqual(ListeningStatus.Accepting, StatusOf(runtime, queue)));
        Assert.Contains(listeners, listener => listener.Uri.ToString().Contains($"wolverine.retries.{Service}", StringComparison.OrdinalIgnoreCase));
        Assert.Contains(listeners, listener => listener.Uri.ToString().Contains("wolverine.response.", StringComparison.OrdinalIgnoreCase));
        Assert.DoesNotContain(listeners, listener => listener.Role == "Application" && !gated.Contains(listener.Uri) && listener.Uri.Scheme == "local");
        Assert.Empty(host.Services.GetRequiredService<ListenerAllowlist>().Unaccounted(listeners.Select(l => l.Uri), gated));
    }

    /// <summary>
    /// Wolverine's local routing convention left on: a buffered local queue per handled message type, accepting while the
    /// gates are closed (the first run of 02.12) - the start's allowlist check fails the start and names them.
    /// </summary>
    [Fact]
    public async Task AListenerNeitherGatedNorOnTheAllowlistFailsTheStart()
    {
        var databases = await NewDatabasesAsync();
        using var host = CapabilitiesHost.Build(
            databases, new CapabilityLogs(TimeProvider.System), serviceBus.NewBus(), conventionalLocalRouting: true);

        var refused = await Assert.ThrowsAsync<UnaccountedListenerException>(() => host.StartAsync(CancellationToken.None));
        output.WriteLine($"the start refused: {refused.Message}");
        Assert.Contains("local://ubisum.spike.wolverine.capabilities.evidence.evidencerequested", refused.Message, StringComparison.Ordinal);
        Assert.Contains("local://ubisum.spike.wolverine.capabilities.incident.incidentreported", refused.Message, StringComparison.Ordinal);
    }

    /// <summary>
    /// The start's window on a subscription, forced: Evidence's subscription listener started while Evidence's gate stays
    /// closed (as between Wolverine's start and the gate's close at start, or a claim just before a stop). The runner's
    /// check refuses it, the error policy pauses the listener and defers the message. Where does it go - Evidence's inbox,
    /// unowned, and/or a copy in the service's retries queue - who takes the copy, and how often is it handled once the
    /// gate opens? Printed in full; the one invariant asserted: handled exactly once.
    /// </summary>
    [Fact]
    public async Task ASubscriptionsMessageForcedToTheClosedGateIsHandledOnceAfterTheOpening()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        var bus = serviceBus.NewBus();
        var recorder = new LogRecorder("A");
        using var host = await StartAsync(databases, logs, bus, recorder);
        var runtime = host.Services.GetRequiredService<IWolverineRuntime>();
        var gates = host.Services.GetRequiredService<Gates>();
        var retriesBefore = await PeekRetriesAsync();

        await gates.For(CapabilitiesHost.IncidentQueue).OpenAsync();
        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(40));
        await WaitAsync(() => logs.Incident.Handled.Count == 1);
        await WaitUntilAsync(async () => await PeekAsync(bus) == 1);

        var forced = Stopwatch.StartNew();
        var circuit = runtime.Endpoints.FindListenerCircuit(bus.EvidenceSubscriptionQueue)!;
        await circuit.StartAsync();
        await WaitUntilAsync(async () => await PeekAsync(bus) == 0);
        await Task.Delay(TimeSpan.FromSeconds(10), CancellationToken.None);

        output.WriteLine($"forced: Evidence's subscription listener started with the gate closed; 10 s later its status {circuit.Status}, handled {logs.Evidence.Handled.Count}, in the subscription {await PeekAsync(bus)}, in its dead-letter queue {await PeekAsync(bus, SubQueue.DeadLetter)}");
        output.WriteLine($"the retries queue: {retriesBefore} before, {await PeekRetriesAsync()} now; its dead-letter queue {await PeekRetriesAsync(SubQueue.DeadLetter)}");
        await DumpAsync(databases, "after the forced delivery");
        PrintLines(recorder, forced, "while closed");

        var opened = DateTimeOffset.UtcNow;
        await gates.For(bus.EvidenceSubscriptionQueue).OpenAsync();
        await WaitAsync(() => logs.Evidence.Handled.Count >= 1);
        await Task.Delay(TimeSpan.FromSeconds(15), CancellationToken.None);

        var handled = logs.Evidence.Handled.Where(h => h.Number == 40).ToList();
        output.WriteLine($"the gate opened -> handled {handled.Count} time(s): {string.Join(", ", handled.Select(h => $"after {(h.At - opened).TotalMilliseconds:0} ms, attempt {h.Attempt}"))}");
        output.WriteLine($"the retries queue now {await PeekRetriesAsync()}, its dead-letter queue {await PeekRetriesAsync(SubQueue.DeadLetter)}");
        await DumpAsync(databases, "15 s after the opening");
        PrintLines(recorder, forced, "in all");

        Assert.Single(handled);
    }

    /// <summary>
    /// A business listener held by a gate but buffered (Evidence's subscription): the start fails, naming it - every business
    /// listener durable, so a deferral goes back to the capability's inbox, never to the broker (the author, 02.12).
    /// </summary>
    [Fact]
    public async Task ABusinessListenerThatIsNotDurableFailsTheStart()
    {
        var databases = await NewDatabasesAsync();
        var bus = serviceBus.NewBus();
        using var host = CapabilitiesHost.Build(
            databases, new CapabilityLogs(TimeProvider.System), bus, bufferedEvidenceListener: true);

        var refused = await Assert.ThrowsAsync<NonDurableBusinessListenerException>(() => host.StartAsync(CancellationToken.None));
        output.WriteLine($"the start refused: {refused.Message}");
        Assert.Contains(bus.EvidenceSubscriptionQueue.ToString(), refused.Message, StringComparison.Ordinal);
    }

    private sealed record ListenerLine(Uri Uri, string Role, string Mode, ListeningStatus Status);

    private static IReadOnlyList<ListenerLine> Listeners(IWolverineRuntime runtime) =>
    [
        .. runtime.Options.Transports.AllEndpoints()
            .Where(endpoint => endpoint.IsListener)
            .Select(endpoint => new ListenerLine(
                endpoint.Uri,
                endpoint.Role.ToString(),
                endpoint.Mode.ToString(),
                StatusOf(runtime, endpoint.Uri) ?? ListeningStatus.Unknown))
            .OrderBy(line => line.Uri.ToString(), StringComparer.Ordinal),
    ];

    private static ListeningStatus? StatusOf(IWolverineRuntime runtime, Uri uri) =>
        runtime.Endpoints.FindListenerCircuit(uri)?.Status;

    private async Task<IReadOnlyList<string>> SystemQueuesAsync()
    {
        var administration = new ServiceBusAdministrationClient(serviceBus.ManagementConnectionString);
        var names = new List<string>();
        await foreach (var queue in administration.GetQueuesAsync(CancellationToken.None))
        {
            if (queue.Name.StartsWith("wolverine", StringComparison.OrdinalIgnoreCase))
            {
                names.Add($"{queue.Name} (auto-delete on idle {queue.AutoDeleteOnIdle})");
            }
        }

        return names;
    }

    private async Task<long> PeekRetriesAsync(SubQueue queue = SubQueue.None)
    {
        await using var client = new ServiceBusClient(serviceBus.ConnectionString);
        await using var receiver = client.CreateReceiver(
            $"wolverine.retries.{Service}", new ServiceBusReceiverOptions { SubQueue = queue });
        var messages = await receiver.PeekMessagesAsync(100, cancellationToken: CancellationToken.None);
        return messages.Count;
    }

    private void PrintLines(LogRecorder recorder, Stopwatch since, string label)
    {
        var lines = recorder.Lines
            .Where(line => line.Level is LogLevel.Warning or LogLevel.Error or LogLevel.Critical
                || line.Category.Contains("AzureServiceBus", StringComparison.Ordinal)
                || line.Text.Contains("retries", StringComparison.OrdinalIgnoreCase))
            .ToList();
        output.WriteLine($"{label}: {lines.Count} warning, error or bus line(s)");
        foreach (var line in lines.Take(60))
        {
            output.WriteLine($"  {line.At:HH:mm:ss.fff} {line.Level} {line.Category}: {line.Text}");
        }
    }

    private static async Task WaitUntilAsync(Func<Task<bool>> condition)
    {
        var deadline = DateTimeOffset.UtcNow + Patience;
        while (!await condition())
        {
            Assert.True(DateTimeOffset.UtcNow < deadline, "not in time");
            await Task.Delay(TimeSpan.FromMilliseconds(200), CancellationToken.None);
        }
    }
}
