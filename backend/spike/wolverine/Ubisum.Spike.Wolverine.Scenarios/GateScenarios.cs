using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Wolverine;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 1 - the late start (Kernel spec 13.10, 58: "the gate decides who listens — the late start and drain of a
/// capability's business listeners …, durable local queues in Combined included; the store's scheduled polling and the
/// recovery of a departed node's envelopes only after the gate opens"; "If the late start is impossible, the delivery
/// design is changed before it is adopted").
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed partial class GateScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(20);
    private static readonly TimeSpan BeyondTheFirstRecovery = TimeSpan.FromSeconds(7);

    [Fact]
    public async Task AMessageSentWhileTheGateIsClosedWaitsUnclaimedAndIsHandledOnceAfterItOpens()
    {
        var schema = database.NewSchema();
        using var a = await StartAsync(schema, "A");
        var bus = a.Services.GetRequiredService<IMessageBus>();
        Assert.Equal([ListeningStatus.Paused], Gate(a).Statuses());

        for (var number = 1; number <= 3; number++)
        {
            await bus.PublishAsync(new Ping(number));
        }

        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(Log(a).Handled);
        Assert.Equal([("Incoming", 0), ("Incoming", 0), ("Incoming", 0)], await database.InboxAsync(schema));

        var opened = DateTimeOffset.UtcNow;
        await Gate(a).OpenAsync();
        await bus.PublishAsync(new Ping(4));
        await HandledAsync(a, 4);

        output.WriteLine($"the gate opened -> all three handled after {(Log(a).Handled.Where(h => h.Number <= 3).Max(h => h.At) - opened).TotalSeconds:0.0} s; the live one after {(Log(a).Handled.Single(h => h.Number == 4).At - opened).TotalSeconds:0.0} s");
        var live = Log(a).Handled.Single(h => h.Number == 4).At;
        Assert.All(Log(a).Handled.Where(h => h.Number <= 3), h => Assert.True(h.At <= live + TimeSpan.FromMilliseconds(500), $"{h.Number} handled {(h.At - live).TotalMilliseconds:0} ms after the live one"));
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([1, 2, 3, 4], Log(a).Handled.Select(h => h.Number).Order());
    }

    [Fact]
    public async Task AScheduledMessageDueWhileTheGateIsClosedWaitsUntilItOpens()
    {
        var schema = database.NewSchema();
        var logs = new LogRecorder("A");
        using var a = await StartAsync(schema, "A", logs);
        await a.Services.GetRequiredService<IMessageBus>().ScheduleAsync(new Ping(9), TimeSpan.FromSeconds(1));

        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(Log(a).Handled);
        Assert.Equal([("Incoming", 0)], await database.InboxAsync(schema));
        foreach (var line in logs.Lines.Where(l => l.Level is LogLevel.Warning or LogLevel.Error or LogLevel.Critical))
        {
            output.WriteLine($"{line.Level} {line.Category}: {line.Text[..Math.Min(line.Text.Length, 300)]}");
        }

        await Gate(a).OpenAsync();
        await HandledAsync(a, 1);
    }

    [Fact]
    public async Task AMessageWaitingBeforeTheProcessStartsIsNotHandledBeforeItsGateOpens()
    {
        var schema = database.NewSchema();
        using (var a = await StartAsync(schema, "A"))
        {
            var bus = a.Services.GetRequiredService<IMessageBus>();
            await bus.PublishAsync(new Ping(11));
            await bus.PublishAsync(new Ping(12));
            await a.StopAsync(CancellationToken.None);
        }

        using var b = await StartAsync(schema, "B");
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(Log(b).Handled);
        Assert.Equal([("Incoming", 0), ("Incoming", 0)], await database.InboxAsync(schema));

        await Gate(b).OpenAsync();
        await HandledAsync(b, 2);
        Assert.All(Log(b).Handled, h => Assert.Equal("B", h.Node));
    }

    [Fact]
    public async Task TheGateClosingAtTheStopDrainsTheMessageInFlightAndLeavesTheNextOneWaiting()
    {
        var schema = database.NewSchema();
        using var a = await StartAsync(schema, "A");
        await Gate(a).OpenAsync();
        var bus = a.Services.GetRequiredService<IMessageBus>();
        await bus.PublishAsync(new SlowPing(21));
        await UntilAsync(() => Log(a).StartedSlow.Count == 1, "the slow message started");

        var drain = Gate(a).CloseAndDrainAsync();
        await Task.Delay(TimeSpan.FromSeconds(1), CancellationToken.None);
        Assert.False(drain.IsCompleted, "the drain must wait for the message in flight");

        a.Services.GetRequiredService<SlowHandling>().Release();
        await drain.WaitAsync(Patience, CancellationToken.None);
        Assert.Equal([21], Log(a).Handled.Select(h => h.Number));

        await bus.PublishAsync(new Ping(22));
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Equal([21], Log(a).Handled.Select(h => h.Number));
        Assert.Contains(("Incoming", 0), await database.InboxAsync(schema));
    }

    private async Task<IHost> StartAsync(string schema, string node, LogRecorder? logs = null)
    {
        var host = SpikeHost.Build(database.ConnectionString, schema, node, logs);
        await host.StartAsync(CancellationToken.None);
        return host;
    }

    private static ListenerGate Gate(IHost host) => host.Services.GetRequiredService<ListenerGate>();

    private static HandledLog Log(IHost host) => host.Services.GetRequiredService<HandledLog>();

    private static Task HandledAsync(IHost host, int count) =>
        UntilAsync(() => Log(host).Handled.Count >= count, $"{count} handled");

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
