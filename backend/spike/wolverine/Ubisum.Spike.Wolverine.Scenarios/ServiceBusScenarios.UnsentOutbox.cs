using System.Diagnostics;
using System.Globalization;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;
using Ubisum.Spike.Wolverine.Capabilities;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, item (1) - a committed, unsent outbox (Kernel spec 13.10, 58): over Azure Service Bus, X's process killed
/// between its commit and the send. X's transaction wrote its document and the outbox row of its message to Y in X's
/// database, then the process died before Wolverine sent the row to the topic. When, and by whom, is that row sent?
/// <para>
/// By Wolverine's code (6.66.0): an outbox row is owned by the node that wrote it; the durability agent of X's database
/// sends only rows owned by any node (<c>owner_id = 0</c>, every 5 s); its orphan sweep (every 5 s) releases a node's
/// rows to any node once that node is gone from the node table - which the leader does after <c>StaleNodeTimeout</c>
/// (1 min) of silence and two of its health checks (10 s apart). The next generation's host is started at once after
/// the kill, both its gates opened.
/// </para>
/// <para>
/// Measured in CI (01.12, the first run): Wolverine's default - the row released 80.3 s after the kill, handled by Y
/// 85.4 s; with <c>OutboxStaleTime</c> 10 s (an outbox row older than it released even if its owner lives) - 69.6 s and
/// 74.9 s, no better: the pass that releases stale rows is the durability agent's, and the agent of X's database stays
/// assigned to the dead node until the leader ejects it - so nothing runs that pass before the ejection. Removed; the
/// lever is the ejection itself, <c>StaleNodeTimeout</c>.
/// </para>
/// </summary>
public sealed partial class ServiceBusScenarios
{
    private static readonly TimeSpan PastTheEjection = TimeSpan.FromSeconds(150);
    private static readonly TimeSpan AfterTheHandling = TimeSpan.FromSeconds(10);

    /// <summary>Wolverine's default in <c>Balanced</c>: the row waits for its dead node's ejection.</summary>
    [Fact]
    public Task ACommittedUnsentOutboxRowOfAKilledProcessIsSentAfterItsNodeIsEjected() =>
        KilledBetweenCommitAndSendAsync(staleNodeTimeout: null, number: 40);

    /// <summary>Wolverine's <c>StaleNodeTimeout</c> at 20 s (twice its health checks' 10 s): the dead node ejected sooner.</summary>
    [Fact]
    public Task ACommittedUnsentOutboxRowOfAKilledProcessIsSentSoonerWithAShorterStaleNodeTimeout() =>
        KilledBetweenCommitAndSendAsync(staleNodeTimeout: TimeSpan.FromSeconds(20), number: 41);

    private async Task KilledBetweenCommitAndSendAsync(TimeSpan? staleNodeTimeout, int number)
    {
        var label = staleNodeTimeout is null ? "StaleNodeTimeout 1 min (default)" : $"StaleNodeTimeout {staleNodeTimeout.Value.TotalSeconds:0} s";
        var databases = await NewDatabasesAsync();
        var bus = serviceBus.NewBus();

        using var x = ReplicaProcess.StartCapabilities(
            databases.Host,
            databases.Incident,
            databases.Evidence,
            bus.ConnectionString,
            bus.ManagementConnectionString,
            bus.EvidenceRequestedTopic,
            $"{number.ToString(CultureInfo.InvariantCulture)}:AfterCommit",
            staleNodeTimeout is null ? "default" : staleNodeTimeout.Value.TotalSeconds.ToString("0", CultureInfo.InvariantCulture));
        var committed = await x.LineAsync(line => line == $"HELD {number} AfterCommit", TimeSpan.FromSeconds(90));
        var held = await OutboxOwnersAsync(databases);
        var inTheSubscription = await PeekAsync(bus);
        output.WriteLine($"{label}: X committed and holds before the send - outbox rows in X's database: owners [{string.Join(", ", held)}]; in Y's subscription: {inTheSubscription}");
        Assert.Single(held);
        Assert.NotEqual(0, held[0]);
        Assert.Equal(0, inTheSubscription);

        var killed = x.Kill();
        output.WriteLine($"{label}: X killed {(killed - committed.At).TotalMilliseconds:0} ms after its commit");

        var logs = new CapabilityLogs(TimeProvider.System);
        using var next = await StartAsync(databases, logs, bus, staleNodeTimeout: staleNodeTimeout);
        foreach (var gate in next.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        var opened = DateTimeOffset.UtcNow;
        output.WriteLine($"{label}: the next host's gates opened {(opened - killed).TotalSeconds:0.0} s after the kill");

        DateTimeOffset? released = null, sent = null;
        var watch = Stopwatch.StartNew();
        while (logs.Evidence.Handled.Count == 0)
        {
            Assert.True(watch.Elapsed < PastTheEjection, $"{label}: not handled within {PastTheEjection.TotalSeconds:0} s of the kill; outbox owners [{string.Join(", ", await OutboxOwnersAsync(databases))}]");
            var owners = await OutboxOwnersAsync(databases);
            released ??= owners.Contains(0) ? DateTimeOffset.UtcNow : null;
            sent ??= owners.Count == 0 ? DateTimeOffset.UtcNow : null;
            await Task.Delay(TimeSpan.FromMilliseconds(250), CancellationToken.None);
        }

        var handled = logs.Evidence.Handled[0];
        output.WriteLine(
            $"{label}: after the kill - the row released to any node {Seconds(released, killed)}, sent (gone from the outbox) {Seconds(sent, killed)}, handled by Y {(handled.At - killed).TotalSeconds:0.0} s (attempt {handled.Attempt})");

        await Task.Delay(AfterTheHandling, CancellationToken.None);
        await DumpAsync(databases, $"{label}, {AfterTheHandling.TotalSeconds:0} s after Y's handling");
        Assert.Equal([number], logs.Evidence.Handled.Select(h => h.Number));
        Assert.Equal(1, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.mt_doc_evidencerecord"));
        Assert.Equal(1, await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM incident.mt_doc_incidentrecord"));
        Assert.Empty(await OutboxOwnersAsync(databases));
    }

    private static string Seconds(DateTimeOffset? at, DateTimeOffset from) =>
        at is null ? "(not seen between two polls)" : $"{(at.Value - from).TotalSeconds:0.0} s";

    /// <summary>The owner of every row in Incident's outbox (X's database).</summary>
    private static async Task<IReadOnlyList<int>> OutboxOwnersAsync(CapabilitiesHost.Databases databases)
    {
        await using var connection = new NpgsqlConnection(databases.Incident);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand("SELECT owner_id FROM incident.wolverine_outgoing_envelopes", connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var owners = new List<int>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            owners.Add(reader.GetInt32(0));
        }

        return owners;
    }
}
