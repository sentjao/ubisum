using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 2 - a handover between two processes of one capability (Kernel spec 13.10, 58). The messages queued
/// in the handover's gap (both gates closed, owner 0) are handled as soon as the new generation's gate opens, because
/// the opening runs Wolverine's own recovery step itself (<see cref="ListenerGate.OpenAsync"/>; the author, 30.11:
/// "it is a good idea to trigger the agent when we need, i.e. when lease was acquired"). Without it they waited for
/// Wolverine's durability agent - measured 30.11: 12.0 s after the opening when the old process stopped at once,
/// 29.7 s when it drained 20 s more, 60.0 s when it was killed - because the agent stays on the old process (its
/// queue paused) while that process lives, and on a killed one until its heartbeat is a minute old.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class HandoverScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    /// <summary>
    /// How much later than a live message - sent right after the opening - the gap's messages may be handled. Measured
    /// against the live one, not against the opening: the first handling in a process also pays a one-time cost
    /// (2.6 s on the author's machine, 30.11 - most likely the handler's code generated at its first use, point (5)),
    /// and both pay it alike.
    /// </summary>
    private static readonly TimeSpan WithTheLiveOne = TimeSpan.FromMilliseconds(500);

    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(20);
    private static readonly TimeSpan Leadership = TimeSpan.FromSeconds(60);

    [Theory]
    [InlineData(0)]
    [InlineData(20)]
    public async Task TheGapsMessagesAreHandledAtTheNewGenerationsOpeningWhileTheOldProcessStillHoldsWolverinesAgent(int oldStaysSeconds)
    {
        var schema = database.NewSchema();
        var logsA = new LogRecorder("A");
        var a = SpikeHost.Build(database.ConnectionString, schema, "A", logsA);
        await a.StartAsync(CancellationToken.None);
        var handledByA = Log(a);
        await Gate(a).OpenAsync();
        await UntilAsync(() => RunsTheAgent(logsA), "A running Wolverine's durability agent", Leadership);

        using var b = SpikeHost.Build(database.ConnectionString, schema, "B");
        await b.StartAsync(CancellationToken.None);
        var busB = b.Services.GetRequiredService<IMessageBus>();

        await Gate(a).CloseAndDrainAsync();
        for (var number = 11; number <= 13; number++)
        {
            await busB.PublishAsync(new Ping(number));
        }

        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        var opened = DateTimeOffset.UtcNow;
        await Gate(b).OpenAsync();
        await busB.PublishAsync(new Ping(21));
        var stopA = StopLaterAsync(a, TimeSpan.FromSeconds(oldStaysSeconds));

        await UntilAsync(() => Log(b).Handled.Count >= 4, "the gap's three and the live one handled by B", Patience);
        Report(Log(b), opened);
        AssertHandledWithTheLiveOne(Log(b));
        await stopA;
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([11, 12, 13, 21], Log(b).Handled.Select(h => h.Number).Order());
        Assert.Empty(handledByA.Handled);
    }

    [Fact]
    public async Task AfterTheOldProcessIsKilledTheGapsMessagesAreHandledAtTheOpeningAndItsInFlightMessageWhenWolverineEjectsIt()
    {
        var schema = database.NewSchema();
        using var a = ReplicaProcess.Start(database.ConnectionString, schema, "A");
        await a.LineAsync(line => line.Contains("Successfully started agent wolverinedb", StringComparison.Ordinal), Leadership);

        using var b = SpikeHost.Build(database.ConnectionString, schema, "B");
        b.Services.GetRequiredService<SlowHandling>().Release();
        await b.StartAsync(CancellationToken.None);
        var busB = b.Services.GetRequiredService<IMessageBus>();
        await busB.PublishAsync(new SlowPing(99));
        await a.LineAsync(line => line == "STARTED 99", TimeSpan.FromSeconds(30));

        var killed = a.Kill();
        for (var number = 11; number <= 13; number++)
        {
            await busB.PublishAsync(new Ping(number));
        }

        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        var opened = DateTimeOffset.UtcNow;
        await Gate(b).OpenAsync();
        await busB.PublishAsync(new Ping(21));

        await UntilAsync(() => Log(b).Handled.Count >= 4, "the gap's three and the live one handled by B", Patience);
        AssertHandledWithTheLiveOne(Log(b));
        await UntilAsync(() => Log(b).Handled.Any(h => h.Number == 99), "the killed process's in-flight message handled by B", TimeSpan.FromSeconds(150));
        Report(Log(b), opened);
        output.WriteLine($"99 handled {(Log(b).Handled.Single(h => h.Number == 99).At - killed).TotalSeconds:0.0} s after the kill (Wolverine ejects the dead node)");
        await Task.Delay(TimeSpan.FromSeconds(2), CancellationToken.None);
        Assert.Equal([11, 12, 13, 21, 99], Log(b).Handled.Select(h => h.Number).Order());
    }

    /// <summary>The gap's messages (11–13) handled no later than the live one (21) and a little.</summary>
    private static void AssertHandledWithTheLiveOne(HandledLog log)
    {
        var live = log.Handled.Single(h => h.Number == 21).At;
        Assert.All(log.Handled.Where(h => h.Number is >= 11 and <= 13), h => Assert.True(
            h.At <= live + WithTheLiveOne,
            $"{h.Number} handled {(h.At - live).TotalMilliseconds:0} ms after the live one"));
    }

    private static bool RunsTheAgent(LogRecorder logs) =>
        logs.Lines.Any(line => line.Text.Contains("Successfully started agent wolverinedb", StringComparison.Ordinal));

    private static async Task StopLaterAsync(IHost host, TimeSpan after)
    {
        await Task.Delay(after, CancellationToken.None);
        await host.StopAsync(CancellationToken.None);
        host.Dispose();
    }

    private void Report(HandledLog log, DateTimeOffset opened)
    {
        foreach (var handling in log.Handled.OrderBy(h => h.At))
        {
            output.WriteLine($"{handling.Number} handled by {handling.Node} at attempt {handling.Attempt}, {(handling.At - opened).TotalMilliseconds:0} ms after the opening");
        }
    }

    private static ListenerGate Gate(IHost host) => host.Services.GetRequiredService<ListenerGate>();

    private static HandledLog Log(IHost host) => host.Services.GetRequiredService<HandledLog>();

    private static async Task UntilAsync(Func<bool> condition, string what, TimeSpan patience)
    {
        var deadline = DateTimeOffset.UtcNow + patience;
        while (!condition())
        {
            if (DateTimeOffset.UtcNow > deadline)
            {
                throw new TimeoutException($"{what}: not within {patience.TotalSeconds:0} s");
            }

            await Task.Delay(TimeSpan.FromMilliseconds(50), CancellationToken.None);
        }
    }
}
