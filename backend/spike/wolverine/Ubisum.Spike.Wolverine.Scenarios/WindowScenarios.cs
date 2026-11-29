using System.Diagnostics;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Wolverine;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 1 - the start's window, closed by the runner's gate check (the author, 29.11: "May we block not the
/// job which pushes to the queue, but the one which pops from the queue?"). Each scenario forces the window - the gate
/// closed while its queue still accepts - which in production lasts milliseconds between the queue's construction and
/// its pause at start, and which no timing guards. A message reaching the closed gate is not handled: it goes back to
/// the inbox, unowned, its queue paused; and it is handled once after the gate opens.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class WindowScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(20);
    private static readonly TimeSpan BeyondTheFirstRecovery = TimeSpan.FromSeconds(7);

    [Fact]
    public async Task AMessageReachingTheClosedGateThroughAnAcceptingQueueGoesBackToTheInboxUnownedAndIsHandledOnceAfterItOpens()
    {
        var schema = database.NewSchema();
        var logs = new LogRecorder("A");
        using var a = await StartAsync(schema, "A", logs);
        Assert.False(Gate(a).IsOpen);
        Assert.Equal([ListeningStatus.Accepting], Gate(a).Statuses());

        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new Ping(31));
        await UntilAsync(() => Gate(a).Statuses().SequenceEqual([ListeningStatus.Paused]), "the queue paused by the gate check");

        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(Log(a).Handled);
        Assert.Equal([("Incoming", 0)], await database.InboxAsync(schema));
        output.WriteLine($"attempts in the inbox while the gate is closed: {string.Join(", ", await database.AttemptsAsync(schema))}");
        var bounces = Report(logs);
        Assert.InRange(bounces, 1, 2);

        await Gate(a).OpenAsync();
        await HandledAsync(a, 1);
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([31], Log(a).Handled.Select(h => h.Number));
        output.WriteLine($"handled once, at attempt {Log(a).Handled.Single().Attempt}");
    }

    [Fact]
    public async Task MessagesWaitingBeforeTheProcessStartsAndRecoveredIntoAnAcceptingQueueGoBackUnhandledUntilTheGateOpens()
    {
        var schema = database.NewSchema();
        using (var a = await StartAsync(schema, "A", pauseQueuesAtStart: true))
        {
            var bus = a.Services.GetRequiredService<IMessageBus>();
            for (var number = 41; number <= 45; number++)
            {
                await bus.PublishAsync(new Ping(number));
            }

            await a.StopAsync(CancellationToken.None);
        }

        var logs = new LogRecorder("B");
        using var b = await StartAsync(schema, "B", logs);
        await UntilAsync(() => Gate(b).Statuses().SequenceEqual([ListeningStatus.Paused]), "the queue paused by the gate check");

        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(Log(b).Handled);
        Assert.All(await database.InboxAsync(schema), row => Assert.Equal(("Incoming", 0), row));
        output.WriteLine($"attempts in the inbox while the gate is closed: {string.Join(", ", await database.AttemptsAsync(schema))}");
        var bounces = Report(logs);
        Assert.InRange(bounces, 1, 5);

        await Gate(b).OpenAsync();
        await HandledAsync(b, 5);
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([41, 42, 43, 44, 45], Log(b).Handled.Select(h => h.Number).Order());
        output.WriteLine($"handled once each, at attempts {string.Join(", ", Log(b).Handled.OrderBy(h => h.Number).Select(h => h.Attempt))}");
    }

    [Fact]
    public async Task AStopBetweenAListenersClaimAndTheGateCheckBouncesTheMessageBackForTheNextGeneration()
    {
        var schema = database.NewSchema();
        var logs = new LogRecorder("A");
        var a = SpikeHost.Build(database.ConnectionString, schema, "A", logs, pauseQueuesAtStart: true, holdBeforeTheGate: true);
        await a.StartAsync(CancellationToken.None);
        await Gate(a).OpenAsync();
        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new Ping(71));
        var hold = a.Services.GetRequiredService<ClaimHold>();
        await UntilAsync(() => hold.Arrived == 1, "the message claimed and held before the gate check");

        var stopping = Stopwatch.StartNew();
        var drain = Gate(a).CloseAndDrainAsync();
        await Task.Delay(TimeSpan.FromMilliseconds(500), CancellationToken.None);
        hold.Release();
        await drain.WaitAsync(Patience, CancellationToken.None);
        await a.StopAsync(CancellationToken.None);
        output.WriteLine($"the gate closed, the hold released -> drained and stopped in {stopping.Elapsed.TotalMilliseconds:0} ms");
        Assert.Empty(Log(a).Handled);
        Assert.Equal([("Incoming", 0)], await database.InboxAsync(schema));
        Assert.Equal(0, await database.DeadLettersAsync(schema));
        output.WriteLine($"attempts in the inbox: {string.Join(", ", await database.AttemptsAsync(schema))}");
        Assert.InRange(Report(logs), 1, 1);
        a.Dispose();

        using var b = await StartAsync(schema, "B", pauseQueuesAtStart: true);
        await Gate(b).OpenAsync();
        await HandledAsync(b, 1);
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([71], Log(b).Handled.Select(h => h.Number));
        output.WriteLine($"the next generation handled it once, at attempt {Log(b).Handled.Single().Attempt}");
    }

    /// <summary>What Wolverine says at Information and above while the gate is closed; the number of bounces.</summary>
    private int Report(LogRecorder logs)
    {
        foreach (var line in logs.Lines.Where(l => l.Level is LogLevel.Information or LogLevel.Warning or LogLevel.Error or LogLevel.Critical))
        {
            output.WriteLine($"{line.Level} {line.Category}: {line.Text[..Math.Min(line.Text.Length, 300)]}");
        }

        var bounces = logs.Lines.Count(l => l.Text.Contains(nameof(GateClosedException), StringComparison.Ordinal));
        output.WriteLine($"lines naming {nameof(GateClosedException)}: {bounces}");
        return bounces;
    }

    private async Task<IHost> StartAsync(string schema, string node, LogRecorder? logs = null, bool pauseQueuesAtStart = false)
    {
        var host = SpikeHost.Build(database.ConnectionString, schema, node, logs, pauseQueuesAtStart);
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
