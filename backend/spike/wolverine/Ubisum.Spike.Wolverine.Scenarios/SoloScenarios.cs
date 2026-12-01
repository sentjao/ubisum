using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, item (5) - <c>Solo</c> shown to recover at once, and why it is not used (Kernel spec 13.10, 58; kernel
/// review 5, item 3: Wolverine in the POC is <c>Balanced</c>). By Wolverine's code (6.66.0): a node in <c>Solo</c> assumes
/// it is the only one - at its start it releases every node's inbox and outbox rows to any node, and it runs every
/// agent itself, with no leader and no ejection. So a killed process's in-flight message is free at the next start,
/// not after the ejection's minute; and a second <c>Solo</c> node beside a live one takes the live one's in-flight
/// message too. Recorded, not adopted.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class SoloScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(60);
    private const int InFlight = 99;

    /// <summary>In <c>Balanced</c> the same message waits for Wolverine's ejection (HandoverScenarios: ~70-76 s).</summary>
    [Fact]
    public async Task ASoloStartTakesAKilledProcesssInFlightMessageAtOnce()
    {
        var schema = database.NewSchema();
        using var a = await InFlightOnASoloReplicaAsync(schema);
        var killed = a.Kill();

        using var b = SpikeHost.Build(database.ConnectionString, schema, "B", mode: DurabilityMode.Solo);
        b.Services.GetRequiredService<SlowHandling>().Release();
        await b.StartAsync(CancellationToken.None);
        await b.Services.GetRequiredService<ListenerGate>().OpenAsync();
        await UntilAsync(() => Log(b).Handled.Any(h => h.Number == InFlight), "the killed process's in-flight message handled by B");

        var handled = Log(b).Handled.Single(h => h.Number == InFlight);
        output.WriteLine($"Solo: the killed process's in-flight message handled by the next Solo node {(handled.At - killed).TotalSeconds:0.0} s after the kill, attempt {handled.Attempt}");
        Assert.True(handled.At - killed < TimeSpan.FromSeconds(20), $"{(handled.At - killed).TotalSeconds:0.0} s");
    }

    /// <summary>Why not: a second <c>Solo</c> node takes a live node's in-flight message - two handlings at once.</summary>
    [Fact]
    public async Task ASecondSoloNodeTakesALiveNodesInFlightMessage()
    {
        var schema = database.NewSchema();
        using var a = await InFlightOnASoloReplicaAsync(schema);

        using var b = SpikeHost.Build(database.ConnectionString, schema, "B", mode: DurabilityMode.Solo);
        b.Services.GetRequiredService<SlowHandling>().Release();
        var started = DateTimeOffset.UtcNow;
        await b.StartAsync(CancellationToken.None);
        await b.Services.GetRequiredService<ListenerGate>().OpenAsync();
        await UntilAsync(() => Log(b).Handled.Any(h => h.Number == InFlight), "the live node's in-flight message handled by B");

        var handled = Log(b).Handled.Single(h => h.Number == InFlight);
        output.WriteLine($"Solo: a second Solo node handled the live node's in-flight message {(handled.At - started).TotalSeconds:0.0} s after its start, attempt {handled.Attempt}, while A still handles it (A's process alive: {!a.HasExited})");
        Assert.False(a.HasExited);
    }

    /// <summary>
    /// A replica in <c>Solo</c> in its own process, its gate open, handling a slow message that never ends there - put
    /// in by a short-lived publisher whose own gate stays closed (stored for any node, owner 0, then taken by A).
    /// </summary>
    private async Task<ReplicaProcess> InFlightOnASoloReplicaAsync(string schema)
    {
        var a = ReplicaProcess.Start(database.ConnectionString, schema, "A", "Solo");
        await a.LineAsync(line => line == "OPEN", Patience);
        using (var publisher = SpikeHost.Build(database.ConnectionString, schema, "P", mode: DurabilityMode.Solo))
        {
            await publisher.StartAsync(CancellationToken.None);
            await publisher.Services.GetRequiredService<IMessageBus>().PublishAsync(new SlowPing(InFlight));
            await publisher.StopAsync(CancellationToken.None);
        }

        await a.LineAsync(line => line == $"STARTED {InFlight}", Patience);
        return a;
    }

    private static HandledLog Log(IHost host) => host.Services.GetRequiredService<HandledLog>();

    private static async Task UntilAsync(Func<bool> condition, string what)
    {
        var deadline = DateTimeOffset.UtcNow + Patience;
        while (!condition())
        {
            if (DateTimeOffset.UtcNow > deadline)
            {
                throw new TimeoutException($"{what}: not within {Patience.TotalSeconds:0} s");
            }

            await Task.Delay(TimeSpan.FromMilliseconds(50), CancellationToken.None);
        }
    }
}
