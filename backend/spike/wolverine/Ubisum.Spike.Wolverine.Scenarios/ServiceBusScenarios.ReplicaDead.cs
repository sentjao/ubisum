using Azure.Messaging.ServiceBus;
using System.Diagnostics;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Ubisum.Spike.Wolverine.Capabilities;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, item (2) - one A replica dead while another lives (Kernel spec 13.10, 58): two replicas of the active
/// generation, both admitted by the shared lease, both gates open - A1 in its own process, A2 the test's host. A1 holds
/// two incidents of its own when it is killed: one committed with its outbox row to Y unsent (<c>AfterCommit</c>), one in
/// flight, nothing committed (<c>BeforeCommit</c>). Shown: A2 keeps handling new input at once; A1's two leftovers - both
/// owned by A1's node in Incident's database - are taken by A2, each handled once by Y; the attempt numbers, the owners,
/// the failure events and the broker's acknowledgement each recorded.
/// </summary>
public sealed partial class ServiceBusScenarios
{
    private static readonly TimeSpan LeaderSettled = TimeSpan.FromSeconds(5);
    private const int Committed = 50, InFlight = 51, Live = 60;

    [Fact]
    public async Task WhenOneReplicaOfTheActiveGenerationDiesTheOtherKeepsWorkingAndTakesItsLeftoversOnceItsNodeIsEjected()
    {
        var databases = await NewDatabasesAsync();
        var bus = serviceBus.NewBus();
        var logs = new CapabilityLogs(TimeProvider.System);
        var recorder = new LogRecorder("A2");
        using var a2 = await StartAsync(databases, logs, bus, recorder);
        foreach (var gate in a2.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        await Task.Delay(LeaderSettled, CancellationToken.None);

        using var a1 = ReplicaProcess.StartCapabilities(
            databases.Host,
            databases.Incident,
            databases.Evidence,
            bus.ConnectionString,
            bus.ManagementConnectionString,
            bus.EvidenceRequestedTopic,
            $"{Committed}:AfterCommit,{InFlight}:BeforeCommit",
            "default");
        await a1.LineAsync(line => line == $"HELD {Committed} AfterCommit", TimeSpan.FromSeconds(90));
        await a1.LineAsync(line => line == $"HELD {InFlight} BeforeCommit", TimeSpan.FromSeconds(30));

        var outbox = await OutboxOwnersAsync(databases);
        var inbox = await SpikeDatabase.InboxAsync(databases.Incident, "incident");
        output.WriteLine($"A1 holds both: Incident's outbox owners [{string.Join(", ", outbox)}]; Incident's inbox [{string.Join(", ", inbox)}]; Y's subscription {await PeekAsync(bus)}");
        Assert.Single(outbox);
        Assert.NotEqual(0, outbox[0]);
        Assert.Contains(("IncidentReported", "Handled", 0), inbox);
        Assert.Contains(("IncidentReported", "Incoming", outbox[0]), inbox);

        var killed = a1.Kill();
        await a2.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(Live));
        await WaitAsync(() => logs.Evidence.Handled.Any(h => h.Number == Live));
        output.WriteLine($"A1 killed; A2's new input X → Y handled by Y {(logs.Evidence.Handled.Single(h => h.Number == Live).At - killed).TotalSeconds:0.0} s after the kill");

        var watch = Stopwatch.StartNew();
        while (!(logs.Evidence.Handled.Any(h => h.Number == Committed) && logs.Evidence.Handled.Any(h => h.Number == InFlight)))
        {
            Assert.True(watch.Elapsed < PastTheEjection, $"A1's leftovers not handled within {PastTheEjection.TotalSeconds:0} s of the kill; outbox owners [{string.Join(", ", await OutboxOwnersAsync(databases))}], Incident's inbox [{string.Join(", ", await SpikeDatabase.InboxAsync(databases.Incident, "incident"))}]");
            await Task.Delay(TimeSpan.FromMilliseconds(250), CancellationToken.None);
        }

        var inFlightAtX = logs.Incident.Handled.Single(h => h.Number == InFlight);
        foreach (var number in new[] { Committed, InFlight })
        {
            var atY = logs.Evidence.Handled.Single(h => h.Number == number);
            output.WriteLine($"A1's {(number == Committed ? "committed, unsent" : "in-flight")} incident {number}: handled by Y {(atY.At - killed).TotalSeconds:0.0} s after the kill (Y's attempt {atY.Attempt})");
        }

        output.WriteLine($"A1's in-flight incident {InFlight}: handled again by A2's Incident {(inFlightAtX.At - killed).TotalSeconds:0.0} s after the kill, attempt {inFlightAtX.Attempt}");

        await Task.Delay(AfterTheHandling, CancellationToken.None);
        await DumpAsync(databases, "10 s after the leftovers");
        // Warning, Error, Critical only: Wolverine also logs its message activity at LogLevel.None (6), above Critical.
        var failures = recorder.Lines.Where(line => line.Level is LogLevel.Warning or LogLevel.Error or LogLevel.Critical).ToList();
        output.WriteLine($"A2's warnings and errors: {failures.Count}");
        foreach (var line in failures.Take(40))
        {
            output.WriteLine($"{line.Level} {line.Category}: {line.Text}");
        }

        Assert.Equal([Committed, InFlight, Live], logs.Evidence.Handled.Select(h => h.Number).Order());
        Assert.All(logs.Evidence.Handled, h => Assert.Equal(1, h.Attempt));
        Assert.Equal([InFlight, Live], logs.Incident.Handled.Select(h => h.Number).Order());
        Assert.Equal(3, await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM incident.mt_doc_incidentrecord"));
        Assert.Equal(3, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.mt_doc_evidencerecord"));
        Assert.Empty(await OutboxOwnersAsync(databases));
        Assert.All(await SpikeDatabase.InboxAsync(databases.Incident, "incident"), row => Assert.Equal("Handled", row.Status));
        Assert.Equal(0, await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM incident.wolverine_dead_letters"));
        Assert.Equal(0, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.wolverine_dead_letters"));
        Assert.Equal((0L, 0L), (await PeekAsync(bus), await PeekAsync(bus, SubQueue.DeadLetter)));
        Assert.DoesNotContain(failures, line => line.Level is LogLevel.Error or LogLevel.Critical);
    }
}
