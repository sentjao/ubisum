using System.Diagnostics;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Wolverine;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 1 - the start's window, closed by the runner's gate check (the author, 29.11: "Just to launch handler
/// when the lease has been acquired"). Each scenario forces the window - the gate closed while its queue still accepts -
/// which in production lasts milliseconds between the queue's construction and its pause at start, and which no timing
/// guards. A message reaching the closed gate waits there, held by this process; its handler runs once the gate opens.
/// The last two scenarios ask what the waiting costs: Wolverine's execution timeout, and the process's stop.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class WindowScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(20);
    private static readonly TimeSpan BeyondTheFirstRecovery = TimeSpan.FromSeconds(7);

    [Fact]
    public async Task AMessageReachingTheClosedGateThroughAnAcceptingQueueWaitsThereAndIsHandledOnceWhenItOpens()
    {
        var schema = database.NewSchema();
        var logs = new LogRecorder("A");
        using var a = await StartAsync(schema, "A", logs);
        Assert.False(Gate(a).IsOpen);
        Assert.Equal([ListeningStatus.Accepting], Gate(a).Statuses());

        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new Ping(31));
        await UntilAsync(() => Gate(a).Waiting == 1, "the message waiting at the gate");

        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);
        Assert.Empty(Log(a).Handled);
        Assert.Equal(1, Gate(a).Waiting);
        var inbox = await database.InboxAsync(schema);
        output.WriteLine($"the inbox while it waits: {string.Join(", ", inbox)}; the queue: {string.Join(", ", Gate(a).Statuses())}");
        Assert.Equal("Incoming", Assert.Single(inbox).Status);
        Assert.NotEqual(0, inbox[0].Owner);

        var opened = Stopwatch.StartNew();
        await Gate(a).OpenAsync();
        await HandledAsync(a, 1);
        output.WriteLine($"the gate opened -> handled after {opened.Elapsed.TotalMilliseconds:0} ms, at attempt {Log(a).Handled.Single().Attempt}");
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([31], Log(a).Handled.Select(h => h.Number));
        Assert.DoesNotContain(await database.InboxAsync(schema), row => row.Status == "Incoming");
        Report(logs);
    }

    [Fact]
    public async Task MessagesOfAnEarlierProcessRecoveredIntoAnAcceptingQueueWaitAtTheGateUntilItOpens()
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
        await UntilAsync(() => Gate(b).Waiting == 5, "the five recovered and waiting at the gate", TimeSpan.FromSeconds(40));
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Empty(Log(b).Handled);
        output.WriteLine($"waiting at the gate: {Gate(b).Waiting}; the inbox: {string.Join(", ", await database.InboxAsync(schema))}");

        var opened = Stopwatch.StartNew();
        await Gate(b).OpenAsync();
        await HandledAsync(b, 5);
        output.WriteLine($"the gate opened -> all five handled after {opened.Elapsed.TotalMilliseconds:0} ms, at attempts {string.Join(", ", Log(b).Handled.OrderBy(h => h.Number).Select(h => h.Attempt))}");
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([41, 42, 43, 44, 45], Log(b).Handled.Select(h => h.Number).Order());
        Report(logs);
    }

    [Fact]
    public async Task AMessageWaitingAtTheGateLongerThanWolverinesExecutionTimeout()
    {
        var schema = database.NewSchema();
        var logs = new LogRecorder("A");
        using var a = await StartAsync(schema, "A", logs, executionTimeout: TimeSpan.FromSeconds(3));
        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new Ping(51));
        await UntilAsync(() => Gate(a).Waiting == 1, "the message waiting at the gate");

        await Task.Delay(TimeSpan.FromSeconds(8), CancellationToken.None);
        output.WriteLine($"8 s later (timeout 3 s): waiting {Gate(a).Waiting}; handled {Log(a).Handled.Count}; the inbox {string.Join(", ", await database.InboxAsync(schema))}; attempts {string.Join(", ", await database.AttemptsAsync(schema))}; dead letters {await database.DeadLettersAsync(schema)}");
        Assert.Empty(Log(a).Handled);

        await Gate(a).OpenAsync();
        await Task.Delay(TimeSpan.FromSeconds(12), CancellationToken.None);
        output.WriteLine($"12 s after the opening: handled {string.Join(", ", Log(a).Handled.Select(h => $"{h.Number}@{h.Attempt}"))}; the inbox {string.Join(", ", await database.InboxAsync(schema))}; dead letters {await database.DeadLettersAsync(schema)}");
        Report(logs);
    }

    [Fact]
    public async Task AProcessStoppingWithAMessageWaitingAtItsGate()
    {
        var schema = database.NewSchema();
        var logs = new LogRecorder("A");
        var a = await StartAsync(schema, "A", logs);
        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new Ping(61));
        await UntilAsync(() => Gate(a).Waiting == 1, "the message waiting at the gate");

        var stopping = Stopwatch.StartNew();
        await a.StopAsync(CancellationToken.None);
        output.WriteLine($"the stop took {stopping.Elapsed.TotalMilliseconds:0} ms; waiting {Gate(a).Waiting}; handled {Log(a).Handled.Count}; the inbox {string.Join(", ", await database.InboxAsync(schema))}; attempts {string.Join(", ", await database.AttemptsAsync(schema))}; dead letters {await database.DeadLettersAsync(schema)}");
        Assert.Empty(Log(a).Handled);
        Report(logs);
        a.Dispose();

        using var b = await StartAsync(schema, "B", pauseQueuesAtStart: true);
        await Gate(b).OpenAsync();
        await Task.Delay(TimeSpan.FromSeconds(12), CancellationToken.None);
        output.WriteLine($"the next process, its gate open 12 s: handled {string.Join(", ", Log(b).Handled.Select(h => $"{h.Number}@{h.Attempt}"))}; the inbox {string.Join(", ", await database.InboxAsync(schema))}; dead letters {await database.DeadLettersAsync(schema)}");
    }

    /// <summary>What Wolverine says at Warning and above.</summary>
    private void Report(LogRecorder logs)
    {
        var lines = logs.Lines.Where(l => l.Level is LogLevel.Warning or LogLevel.Error or LogLevel.Critical).ToList();
        output.WriteLine($"lines at Warning and above: {lines.Count}");
        foreach (var line in lines)
        {
            output.WriteLine($"  {line.Level} {line.Category}: {line.Text[..Math.Min(line.Text.Length, 300)]}");
        }
    }

    private async Task<IHost> StartAsync(
        string schema, string node, LogRecorder? logs = null, bool pauseQueuesAtStart = false, TimeSpan? executionTimeout = null)
    {
        var host = SpikeHost.Build(database.ConnectionString, schema, node, logs, pauseQueuesAtStart, executionTimeout);
        await host.StartAsync(CancellationToken.None);
        return host;
    }

    private static ListenerGate Gate(IHost host) => host.Services.GetRequiredService<ListenerGate>();

    private static HandledLog Log(IHost host) => host.Services.GetRequiredService<HandledLog>();

    private static Task HandledAsync(IHost host, int count) =>
        UntilAsync(() => Log(host).Handled.Count >= count, $"{count} handled");

    private static async Task UntilAsync(Func<bool> condition, string what, TimeSpan? patience = null)
    {
        var deadline = DateTimeOffset.UtcNow + (patience ?? Patience);
        while (!condition())
        {
            if (DateTimeOffset.UtcNow > deadline)
            {
                throw new TimeoutException($"{what}: not within {(patience ?? Patience).TotalSeconds:0} s");
            }

            await Task.Delay(TimeSpan.FromMilliseconds(50), CancellationToken.None);
        }
    }
}
