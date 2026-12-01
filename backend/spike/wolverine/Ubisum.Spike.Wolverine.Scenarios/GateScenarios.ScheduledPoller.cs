using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Npgsql;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, item (4) - how each store's scheduled-envelope poller is started and stopped apart from its listener
/// (Kernel spec 13.10, 58; kernel review 7, item 6), and "a standby that never becomes active while A stays active → A
/// handles its own due retry".
/// <para>
/// By Wolverine's code (6.66.0): the poller is not the durability agent and is not assigned by the leader. Every node
/// starts one per message store with its runtime (<c>StartScheduledJobProcessing</c>) and stops it with its runtime;
/// a pass every 5 s, under the database's transaction-scoped advisory lock, so one node at a time. The winner takes the
/// due rows (owner = itself, <c>Incoming</c>) and hands them to its own listener; if that listener does not accept - its
/// gate closed - it logs the <c>Error</c> "Error trying to enqueue N promoted scheduled envelopes … Releasing them back
/// to any node" and releases them (owner 0), for the durability agent's recovery into an accepting listener. So a
/// standby with its gate closed may win the poll and bounce A's due message; the question is whether A then gets it.
/// </para>
/// <para>
/// Measured 01.12 (Claude's workspace): it depends on where the leader put the store's durability agent. The agent on A -
/// every bounced message recovered by A within seconds. The agent on the standby - the bounced messages (2 of 10) wait,
/// owner 0, for as long as the standby's gate stays closed (over 30 s past their due time here); the standby stopped,
/// A gets them 8.8 s later; the standby admitted, its opening's recovery would take them. So a due message bounced during
/// a handover waits for the handover's end. The scenario stops the standby to show the bound.
/// </para>
/// </summary>
public sealed partial class GateScenarios
{
    private const int Scheduled = 10;
    private static readonly TimeSpan PastItsDueTime = TimeSpan.FromSeconds(30);

    [Fact]
    public Task AStandbyStartedFirstNeverTakesTheActivesDueMessagesAndTheActiveHandlesThemAll() =>
        StandbyBesideTheActiveAsync(standbyFirst: true);

    [Fact]
    public Task AStandbyStartedSecondNeverTakesTheActivesDueMessagesAndTheActiveHandlesThemAll() =>
        StandbyBesideTheActiveAsync(standbyFirst: false);

    private async Task StandbyBesideTheActiveAsync(bool standbyFirst)
    {
        var label = standbyFirst ? "standby first" : "active first";
        var schema = database.NewSchema();
        var logsA = new LogRecorder("A");
        var logsB = new LogRecorder("B");
        IHost a, b;
        if (standbyFirst)
        {
            b = await StartAsync(schema, "B", logsB);
            await Task.Delay(TimeSpan.FromSeconds(5), CancellationToken.None);
            a = await StartAsync(schema, "A", logsA);
        }
        else
        {
            a = await StartAsync(schema, "A", logsA);
            await Task.Delay(TimeSpan.FromSeconds(5), CancellationToken.None);
            b = await StartAsync(schema, "B", logsB);
        }

        using (a)
        using (b)
        {
            await Gate(a).OpenAsync();
            await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
            foreach (var line in await AssignmentsAsync(schema))
            {
                output.WriteLine($"{label}: agent {line}");
            }

            var scheduledAt = DateTimeOffset.UtcNow;
            var bus = a.Services.GetRequiredService<IMessageBus>();
            for (var i = 0; i < Scheduled; i++)
            {
                await bus.ScheduleAsync(new Ping(100 + i), TimeSpan.FromSeconds(3 + i));
            }

            var deadline = scheduledAt + TimeSpan.FromSeconds(3 + Scheduled) + PastItsDueTime;
            while (Log(a).Handled.Count < Scheduled && DateTimeOffset.UtcNow < deadline)
            {
                await Task.Delay(TimeSpan.FromMilliseconds(100), CancellationToken.None);
            }

            var lates = Log(a).Handled
                .Select(h => (h.Number, Late: (h.At - (scheduledAt + TimeSpan.FromSeconds(3 + h.Number - 100))).TotalSeconds))
                .OrderBy(h => h.Number)
                .ToList();
            output.WriteLine($"{label}: handled by A {Log(a).Handled.Count} of {Scheduled}; seconds after each one's due time: {string.Join(", ", lates.Select(l => $"{l.Number}: {l.Late:0.0}"))}");
            output.WriteLine($"{label}: handled by B {Log(b).Handled.Count}; the inbox [{string.Join(", ", await database.InboxAsync(schema))}]");
            foreach (var (node, logs) in new[] { ("A", logsA), ("B", logsB) })
            {
                var bounced = logs.Lines.Count(l => l.Level == LogLevel.Error && l.Text.Contains("promoted scheduled envelopes", StringComparison.Ordinal));
                var other = logs.Lines.Where(l => l.Level is LogLevel.Warning or LogLevel.Error or LogLevel.Critical
                    && !l.Text.Contains("promoted scheduled envelopes", StringComparison.Ordinal)).ToList();
                output.WriteLine($"{label}: {node}'s \"promoted scheduled envelopes\" errors: {bounced}; other warnings and errors: {other.Count}");
                foreach (var line in other.Take(10))
                {
                    output.WriteLine($"{label}: {node}: {line.Level} {line.Category}: {line.Text[..Math.Min(line.Text.Length, 300)]}");
                }
            }

            foreach (var line in await AssignmentsAsync(schema))
            {
                output.WriteLine($"{label}: agent {line}");
            }

            var stuck = Scheduled - Log(a).Handled.Count;
            if (stuck > 0)
            {
                var stopped = DateTimeOffset.UtcNow;
                await b.StopAsync(CancellationToken.None);
                await UntilAsync(() => Log(a).Handled.Count == Scheduled, "the rest handled by A after the standby's stop");
                output.WriteLine($"{label}: {stuck} still waiting {PastItsDueTime.TotalSeconds:0} s past their due time; the standby stopped -> handled by A {(Log(a).Handled.Max(h => h.At) - stopped).TotalSeconds:0.0} s later");
            }

            Assert.Empty(Log(b).Handled);
            Assert.Equal(Enumerable.Range(100, Scheduled), Log(a).Handled.Select(h => h.Number).Order());
            Assert.All(Log(a).Handled, h => Assert.Equal(1, h.Attempt));
        }
    }

    /// <summary>Which node runs which of Wolverine's agents (the durability agent of the store among them).</summary>
    private async Task<IReadOnlyList<string>> AssignmentsAsync(string schema)
    {
        await using var connection = new NpgsqlConnection(database.ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            $"SELECT a.id, coalesce(n.node_number, -1) FROM {schema}.wolverine_node_assignments a LEFT JOIN {schema}.wolverine_nodes n ON n.id = a.node_id ORDER BY a.id",
            connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var lines = new List<string>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            lines.Add($"{reader.GetString(0)} on node {reader.GetInt32(1)}");
        }

        return lines;
    }
}
