using System.Diagnostics;
using Azure.Messaging.ServiceBus;
using Azure.Messaging.ServiceBus.Administration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Spike.Wolverine.Capabilities;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 3b - X → Y through Azure Service Bus (its emulator), as the POC will run it (HLD 8.2; the author,
/// 30.11: "the POC imitates the prod … the spike should imitate POC"): the outbox in X's database, the message type's
/// topic, Y's subscription, Y's inbox in Y's database; Y's gate holding its subscription's listener.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed partial class ServiceBusScenarios(SpikeDatabase database, SpikeServiceBus serviceBus, ITestOutputHelper output)
    : IClassFixture<SpikeServiceBus>
{
    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(30);
    private static readonly TimeSpan BeyondTheFirstRecovery = TimeSpan.FromSeconds(7);
    private static readonly TimeSpan WithTheLiveOne = TimeSpan.FromMilliseconds(500);
    private static readonly TimeSpan AtRest = TimeSpan.FromSeconds(15);

    [Fact]
    public async Task XToYWhileYIsActivatingWaitsInYsSubscriptionThenInYsInboxAndIsHandledOnceWhenYsGateOpens()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        var bus = serviceBus.NewBus();
        using var host = await StartAsync(databases, logs, bus);
        var gates = host.Services.GetRequiredService<Gates>();

        await gates.For(CapabilitiesHost.IncidentQueue).OpenAsync();
        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(2));
        await WaitAsync(() => logs.Incident.Handled.Count == 1);
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);

        await DumpAsync(databases, "before Evidence's gate opens");
        var waiting = await PeekAsync(bus);
        output.WriteLine($"before Evidence's gate opens: {waiting} message(s) in Evidence's subscription");
        Assert.Empty(logs.Evidence.Handled);
        Assert.Equal(1, waiting);
        Assert.Equal(0, await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM incident.wolverine_outgoing_envelopes"));
        Assert.Equal([("IncidentReported", "Handled", 0)], await SpikeDatabase.InboxAsync(databases.Incident, "incident"));
        Assert.Empty(await SpikeDatabase.InboxAsync(databases.Evidence, "evidence"));

        var opened = DateTimeOffset.UtcNow;
        await gates.For(bus.EvidenceSubscriptionQueue).OpenAsync();
        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(3));
        await WaitAsync(() => logs.Evidence.Handled.Count == 2);
        var waited = logs.Evidence.Handled.Single(h => h.Number == 2);
        var live = logs.Evidence.Handled.Single(h => h.Number == 3);
        output.WriteLine($"Evidence's gate opened -> the waiting request handled after {(waited.At - opened).TotalMilliseconds:0} ms (attempt {waited.Attempt}), the live one after {(live.At - opened).TotalMilliseconds:0} ms");
        Assert.True(waited.At <= live.At + WithTheLiveOne, $"the waiting one {(waited.At - live.At).TotalMilliseconds:0} ms after the live one");

        await Task.Delay(TimeSpan.FromSeconds(12), CancellationToken.None);
        await DumpAsync(databases, "12 s after");
        Assert.Equal([2, 3], logs.Evidence.Handled.Select(h => h.Number).Order());
        Assert.Equal(2, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.mt_doc_evidencerecord"));
        Assert.Equal(
            ["EvidenceRequested", "EvidenceRequested"],
            (await SpikeDatabase.InboxAsync(databases.Evidence, "evidence")).Select(row => row.Type));
        Assert.DoesNotContain(await SpikeDatabase.InboxAsync(databases.Incident, "incident"), row => row.Type == "EvidenceRequested");
        Assert.Equal(0, await PeekAsync(bus));
    }

    /// <summary>
    /// A capability's own input queued while its gate is closed (its edge's, HLD 8.2 - here Incident's durable local
    /// queue) waits in its own database, unowned, and is handled as soon as its gate opens - the opening's recovery from
    /// the capability's own store alone (01.12: no stand-in runtime, each queue's messages in one store).
    /// </summary>
    [Fact]
    public async Task ACapabilitysOwnInputQueuedWhileItsGateIsClosedIsHandledAtTheOpening()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        using var host = await StartAsync(databases, logs, serviceBus.NewBus());
        var messages = host.Services.GetRequiredService<IMessageBus>();

        await messages.PublishAsync(new IncidentReported(7));
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(logs.Incident.Handled);
        Assert.Equal([("IncidentReported", "Incoming", 0)], await SpikeDatabase.InboxAsync(databases.Incident, "incident"));
        Assert.Empty(await SpikeDatabase.InboxAsync(databases.Host, "wolverine"));

        var opened = DateTimeOffset.UtcNow;
        await host.Services.GetRequiredService<Gates>().For(CapabilitiesHost.IncidentQueue).OpenAsync();
        await messages.PublishAsync(new IncidentReported(8));
        await WaitAsync(() => logs.Incident.Handled.Count == 2);
        var waited = logs.Incident.Handled.Single(h => h.Number == 7);
        var live = logs.Incident.Handled.Single(h => h.Number == 8);
        output.WriteLine($"Incident's gate opened -> its queued input handled after {(waited.At - opened).TotalMilliseconds:0} ms (attempt {waited.Attempt}), the live one after {(live.At - opened).TotalMilliseconds:0} ms");
        Assert.True(waited.At <= live.At + WithTheLiveOne, $"the queued one {(waited.At - live.At).TotalMilliseconds:0} ms after the live one");
        Assert.Equal(1, waited.Attempt);
    }

    [Fact]
    public async Task FromXsCommitToYsHandling()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        var bus = serviceBus.NewBus();
        using var host = await StartAsync(databases, logs, bus);
        foreach (var gate in host.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        var messages = host.Services.GetRequiredService<IMessageBus>();
        var latencies = new List<double>();
        for (var number = 10; number < 20; number++)
        {
            await messages.PublishAsync(new IncidentReported(number));
            await WaitAsync(() => logs.Evidence.Handled.Any(h => h.Number == number));
            var incident = logs.Incident.Handled.Single(h => h.Number == number);
            var evidence = logs.Evidence.Handled.Single(h => h.Number == number);
            latencies.Add((evidence.At - incident.At).TotalMilliseconds);
        }

        output.WriteLine($"X's handling -> Y's handling, ms: {string.Join(", ", latencies.Select(l => l.ToString("0")))}; median {latencies.Order().ElementAt(latencies.Count / 2):0}");
        output.WriteLine($"one round trip to the broker (a peek), ms: median {await RoundTripAsync(bus):0} - a hop costs at least two (the send, the receive)");
        Assert.All(latencies, latency => Assert.True(latency < 5000, $"{latency:0} ms"));
    }

    [Fact]
    public async Task AMessageSentToATopicWithoutASubscriptionIsNotKept()
    {
        var administration = new ServiceBusAdministrationClient(serviceBus.ManagementConnectionString);
        var topic = $"orphans-{Guid.NewGuid():N}"[..20];
        await administration.CreateTopicAsync(topic, CancellationToken.None);
        await using var client = new ServiceBusClient(serviceBus.ConnectionString);
        await using var sender = client.CreateSender(topic);

        await sender.SendMessageAsync(new ServiceBusMessage("before any subscription"), CancellationToken.None);
        await administration.CreateSubscriptionAsync(topic, "late", CancellationToken.None);
        await sender.SendMessageAsync(new ServiceBusMessage("after the subscription"), CancellationToken.None);

        await using var receiver = client.CreateReceiver(topic, "late");
        var received = await receiver.ReceiveMessagesAsync(10, TimeSpan.FromSeconds(5), CancellationToken.None);
        output.WriteLine($"received by the later subscription: {string.Join(" | ", received.Select(m => m.Body.ToString()))}");
        Assert.Equal(["after the subscription"], received.Select(m => m.Body.ToString()));
    }

    [Fact]
    public async Task APoisonMessageFromXEndsAsADeadLetterInYsDatabase()
    {
        var databases = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        var bus = serviceBus.NewBus();
        using var host = await StartAsync(databases, logs, bus);
        foreach (var gate in host.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(-1));
        var started = Stopwatch.StartNew();
        long inYsDatabase = 0, inXsDatabase = 0, inTheBroker = 0;
        while (started.Elapsed < Patience && inYsDatabase + inXsDatabase + inTheBroker == 0)
        {
            await Task.Delay(TimeSpan.FromMilliseconds(500), CancellationToken.None);
            inYsDatabase = await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.wolverine_dead_letters");
            inXsDatabase = await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM incident.wolverine_dead_letters");
            inTheBroker = await PeekAsync(bus, SubQueue.DeadLetter);
        }

        output.WriteLine($"the poison request's dead letter after {started.Elapsed.TotalSeconds:0.0} s: in Y's database {inYsDatabase}, in X's database {inXsDatabase}, in the subscription's dead-letter queue {inTheBroker}");
        await DumpAsync(databases, "after the dead letter");
        Assert.Equal((1, 0, 0), (inYsDatabase, inXsDatabase, inTheBroker));
    }

    /// <summary>
    /// The connections one process holds at rest (Kernel spec 5.9's budget; the host's database counted 2): with the gates
    /// closed, then open after one message X → Y — each time past the leader's health checks and the durability agents'
    /// first passes. Printed, not asserted: the numbers go into the spec.
    /// </summary>
    [Fact]
    public async Task ConnectionsAtRest()
    {
        var prefix = await database.NewDatabasesAsync();
        var databases = CapabilitiesHost.Databases.On(database.ConnectionString, prefix);
        var logs = new CapabilityLogs(TimeProvider.System);
        using var host = await StartAsync(databases, logs, serviceBus.NewBus());

        await Task.Delay(AtRest, CancellationToken.None);
        await PrintConnectionsAsync(prefix, "the gates closed");

        foreach (var gate in host.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(30));
        await WaitAsync(() => logs.Evidence.Handled.Any(h => h.Number == 30));
        await Task.Delay(AtRest, CancellationToken.None);
        await PrintConnectionsAsync(prefix, "the gates open, at rest");
    }

    /// <summary>
    /// The host's pool held to 2 (Kernel spec 5.9; the author, 01.12: "let's try to measure" — ConnectionsAtRest saw 3
    /// pooled at rest): Npgsql's ceiling and a 5 s wait (5.9 item 4) on Wolverine's main store. See <see cref="BurstAsync"/>.
    /// </summary>
    [Fact]
    public Task TheHostsPoolHeldToTwo() =>
        BurstAsync("the host's pool held to 2", databases => databases with { Host = HeldToTwo(databases.Host) });

    /// <summary>
    /// Every pool held to 2, as Kernel spec 5.9 sets a capability's (the burst of TheHostsPoolHeldToTwo took 5 at once in
    /// each capability's unconstrained pool): the host's and each capability's. See <see cref="BurstAsync"/>.
    /// </summary>
    [Fact]
    public Task EveryPoolHeldToTwo() =>
        BurstAsync(
            "every pool held to 2",
            databases => new CapabilitiesHost.Databases(
                HeldToTwo(databases.Host), HeldToTwo(databases.Incident), HeldToTwo(databases.Evidence)));

    private static string HeldToTwo(string connectionString) =>
        new NpgsqlConnectionStringBuilder(connectionString) { MaxPoolSize = 2, Timeout = 5 }.ConnectionString;

    /// <summary>
    /// The gates closed past the leader's health checks, then open with twenty messages X → Y, then at rest again — with
    /// the ceilings given. Asserts every message handled and no pool exhausted; prints Npgsql's meters, the sessions and
    /// the warnings.
    /// </summary>
    private async Task BurstAsync(string label, Func<CapabilitiesHost.Databases, CapabilitiesHost.Databases> hold)
    {
        using var meters = new NpgsqlMeters();
        var prefix = await database.NewDatabasesAsync();
        var databases = hold(CapabilitiesHost.Databases.On(database.ConnectionString, prefix));
        var logs = new CapabilityLogs(TimeProvider.System);
        var recorder = new LogRecorder("A");
        using var host = await StartAsync(databases, logs, serviceBus.NewBus(), recorder);

        await Task.Delay(AtRest, CancellationToken.None);
        foreach (var gate in host.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        var messages = host.Services.GetRequiredService<IMessageBus>();
        var sent = Stopwatch.StartNew();
        for (var number = 100; number < 120; number++)
        {
            await messages.PublishAsync(new IncidentReported(number));
        }

        await WaitAsync(() => Enumerable.Range(100, 20).All(number => logs.Evidence.Handled.Any(h => h.Number == number)));
        output.WriteLine($"{label}: twenty messages X → Y handled by Y within {sent.ElapsedMilliseconds} ms of the first send");
        await Task.Delay(AtRest, CancellationToken.None);
        await PrintConnectionsAsync(prefix, $"{label}, at rest");
        foreach (var line in meters.Report().Where(line => line.Contains(prefix, StringComparison.Ordinal)))
        {
            output.WriteLine($"{label}: Npgsql meter: {line}");
        }

        var warnings = recorder.Lines.Where(line => line.Level is LogLevel.Warning or LogLevel.Error or LogLevel.Critical).ToList();
        output.WriteLine($"{label}: warnings and errors: {warnings.Count}");
        foreach (var line in warnings.Take(40))
        {
            output.WriteLine($"{line.Level} {line.Category}: {line.Text}");
        }

        Assert.DoesNotContain(warnings, line => line.Text.Contains("exhausted", StringComparison.OrdinalIgnoreCase));
    }

    private async Task PrintConnectionsAsync(string prefix, string when)
    {
        foreach (var line in await database.ConnectionDetailsAsync(prefix))
        {
            output.WriteLine($"{when}: {line}");
        }
    }

    /// <summary>The median of ten peeks at Evidence's subscription: the network's share of a hop, from where the scenario runs.</summary>
    private static async Task<double> RoundTripAsync(CapabilitiesHost.ServiceBus bus)
    {
        await using var client = new ServiceBusClient(bus.ConnectionString);
        await using var receiver = client.CreateReceiver(bus.EvidenceRequestedTopic, CapabilitiesHost.EvidenceSubscription);
        await receiver.PeekMessageAsync(cancellationToken: CancellationToken.None);
        var times = new List<double>();
        for (var i = 0; i < 10; i++)
        {
            var watch = Stopwatch.StartNew();
            await receiver.PeekMessageAsync(cancellationToken: CancellationToken.None);
            times.Add(watch.Elapsed.TotalMilliseconds);
        }

        return times.Order().ElementAt(times.Count / 2);
    }

    private async Task<long> PeekAsync(CapabilitiesHost.ServiceBus bus, SubQueue queue = SubQueue.None)
    {
        await using var client = new ServiceBusClient(bus.ConnectionString);
        await using var receiver = client.CreateReceiver(
            bus.EvidenceRequestedTopic,
            CapabilitiesHost.EvidenceSubscription,
            new ServiceBusReceiverOptions { SubQueue = queue });
        var messages = await receiver.PeekMessagesAsync(100, cancellationToken: CancellationToken.None);
        return messages.Count;
    }

    private async Task DumpAsync(CapabilitiesHost.Databases databases, string when)
    {
        foreach (var (name, connection, schema) in new[] { ("host", databases.Host, "wolverine"), ("incident", databases.Incident, "incident"), ("evidence", databases.Evidence, "evidence") })
        {
            output.WriteLine($"{when}: {name} inbox [{string.Join(", ", await SpikeDatabase.InboxAsync(connection, schema))}], outgoing {await SpikeDatabase.CountAsync(connection, $"SELECT count(*) FROM {schema}.wolverine_outgoing_envelopes")}, dead letters {await SpikeDatabase.CountAsync(connection, $"SELECT count(*) FROM {schema}.wolverine_dead_letters")}");
        }
    }

    private async Task<CapabilitiesHost.Databases> NewDatabasesAsync() =>
        CapabilitiesHost.Databases.On(database.ConnectionString, await database.NewDatabasesAsync());

    private async Task<IHost> StartAsync(
        CapabilitiesHost.Databases databases,
        CapabilityLogs logs,
        CapabilitiesHost.ServiceBus bus,
        ILoggerProvider? logProvider = null,
        TimeSpan? staleNodeTimeout = null,
        EvidenceRules? evidenceRules = null)
    {
        var started = Stopwatch.StartNew();
        var host = CapabilitiesHost.Build(
            databases, logs, bus, logProvider, staleNodeTimeout: staleNodeTimeout, evidenceRules: evidenceRules);
        await host.StartAsync(CancellationToken.None);
        output.WriteLine($"the host of two capabilities over Azure Service Bus started in {started.ElapsedMilliseconds} ms");
        return host;
    }

    private static async Task WaitAsync(Func<bool> condition)
    {
        var deadline = DateTimeOffset.UtcNow + Patience;
        while (!condition())
        {
            Assert.True(DateTimeOffset.UtcNow < deadline, "not in time");
            await Task.Delay(TimeSpan.FromMilliseconds(20), CancellationToken.None);
        }
    }
}
