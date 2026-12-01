using System.Diagnostics;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Npgsql;
using Ubisum.Spike.Wolverine.Capabilities;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;
using Wolverine.Persistence.Durability;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, item (3) - a replay from the dead letters during a handover (Kernel spec 13.10, 58). Generation A's
/// Evidence has a bug: a request X → Y with a negative number fails and ends as a dead letter in Y's database. Generation
/// B fixes it. The replay is requested in the handover's gap: A's gates closed, B started but not yet admitted.
/// <para>
/// By Wolverine's code (6.66.0): a replay marks the dead letter replayable; the durability agent of Y's database moves
/// it, in its next pass (every 5 s), into Y's inbox - <c>Incoming</c>, owner 0, attempts 0, at its listener's address -
/// and recovers it only into that listener on a node where it accepts. So no closed gate may take it, and B's opening
/// (the recovery at the opening) should take it at once.
/// </para>
/// </summary>
public sealed partial class ServiceBusScenarios
{
    private static readonly TimeSpan TwoDurabilityPasses = TimeSpan.FromSeconds(12);
    private const int Poison = -5;

    [Fact]
    public async Task ADeadLetterReplayedDuringAHandoverWaitsForTheNextGenerationsGateAndIsHandledOnceByItsFixedCode()
    {
        var databases = await NewDatabasesAsync();
        var bus = serviceBus.NewBus();
        var logsA = new CapabilityLogs(TimeProvider.System);
        var logsB = new CapabilityLogs(TimeProvider.System);
        using var a = await StartAsync(databases, logsA, bus);
        foreach (var gate in a.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(Poison));
        await WaitForAsync(async () => (await DeadLettersAsync(databases)).Count == 1, "A's dead letter");
        output.WriteLine($"A: the poison request is a dead letter in Y's database: {string.Join(", ", await DeadLettersAsync(databases))}");

        using var b = await StartAsync(databases, logsB, bus, evidenceRules: EvidenceRules.Fixed);
        foreach (var gate in a.Services.GetRequiredService<Gates>().All)
        {
            await gate.CloseAndDrainAsync();
        }

        var store = b.Services.GetRequiredService<IWolverineRuntime>().Stores.FindAncillaryStore(typeof(IEvidenceStore));
        var replayed = DateTimeOffset.UtcNow;
        await store.DeadLetters.MarkDeadLetterEnvelopesAsReplayableAsync();
        output.WriteLine("the handover's gap - A's gates closed, B's not yet open: the replay requested");

        await Task.Delay(TwoDurabilityPasses, CancellationToken.None);
        var inTheGap = await SpikeDatabase.InboxAsync(databases.Evidence, "evidence");
        var deadInTheGap = await DeadLettersAsync(databases);
        output.WriteLine($"{TwoDurabilityPasses.TotalSeconds:0} s after the replay, A still up: Y's inbox [{string.Join(", ", inTheGap)}], dead letters [{string.Join(", ", deadInTheGap)}], attempts [{string.Join(", ", await EvidenceAttemptsAsync(databases))}]");
        Assert.Empty(logsA.Evidence.Handled);
        Assert.Empty(logsB.Evidence.Handled);

        await a.StopAsync(CancellationToken.None);
        await Task.Delay(TwoDurabilityPasses, CancellationToken.None);
        var afterTheStop = await SpikeDatabase.InboxAsync(databases.Evidence, "evidence");
        output.WriteLine($"{TwoDurabilityPasses.TotalSeconds:0} s after A's stop: Y's inbox [{string.Join(", ", afterTheStop)}], dead letters [{string.Join(", ", await DeadLettersAsync(databases))}]");
        Assert.Empty(logsB.Evidence.Handled);

        var opened = DateTimeOffset.UtcNow;
        foreach (var gate in b.Services.GetRequiredService<Gates>().All)
        {
            await gate.OpenAsync();
        }

        await WaitAsync(() => logsB.Evidence.Handled.Count == 1);
        var handled = logsB.Evidence.Handled[0];
        output.WriteLine($"B's gates opened {(opened - replayed).TotalSeconds:0.0} s after the replay; the replayed request handled by B's fixed code {(handled.At - opened).TotalMilliseconds:0} ms after the opening, attempt {handled.Attempt}");

        await Task.Delay(AfterTheHandling, CancellationToken.None);
        await DumpAsync(databases, "10 s after B's handling");
        var history = await SpikeDatabase.CountAsync(
            databases.Evidence, "SELECT coalesce(max(replay_count), 0) FROM evidence.wolverine_dead_letter_history");
        output.WriteLine($"Y's dead-letter history: replay_count {history}");
        Assert.Equal([Poison], logsB.Evidence.Handled.Select(h => h.Number));
        Assert.Empty(logsA.Evidence.Handled);
        Assert.Equal(1, handled.Attempt);
        Assert.Equal(1, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.mt_doc_evidencerecord"));
        Assert.Empty(await DeadLettersAsync(databases));
        Assert.All(await SpikeDatabase.InboxAsync(databases.Evidence, "evidence"), row => Assert.Equal("Handled", row.Status));
        Assert.Equal(1, history);
    }

    /// <summary>Y's dead letters: each one's message type and whether it is marked replayable.</summary>
    private static async Task<IReadOnlyList<string>> DeadLettersAsync(CapabilitiesHost.Databases databases)
    {
        await using var connection = new NpgsqlConnection(databases.Evidence);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand(
            "SELECT message_type, replayable FROM evidence.wolverine_dead_letters ORDER BY sent_at", connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var rows = new List<string>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            rows.Add($"({reader.GetString(0).Split('.')[^1]}, replayable {reader.GetBoolean(1)})");
        }

        return rows;
    }

    private static async Task<IReadOnlyList<int>> EvidenceAttemptsAsync(CapabilitiesHost.Databases databases)
    {
        await using var connection = new NpgsqlConnection(databases.Evidence);
        await connection.OpenAsync(CancellationToken.None);
        await using var command = new NpgsqlCommand("SELECT attempts FROM evidence.wolverine_incoming_envelopes", connection);
        await using var reader = await command.ExecuteReaderAsync(CancellationToken.None);
        var attempts = new List<int>();
        while (await reader.ReadAsync(CancellationToken.None))
        {
            attempts.Add(reader.GetInt32(0));
        }

        return attempts;
    }

    private static async Task WaitForAsync(Func<Task<bool>> condition, string what)
    {
        var watch = Stopwatch.StartNew();
        while (!await condition())
        {
            Assert.True(watch.Elapsed < Patience, $"{what}: not in time");
            await Task.Delay(TimeSpan.FromMilliseconds(250), CancellationToken.None);
        }
    }
}
