using Microsoft.Extensions.Hosting;
using Wolverine.Runtime;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// The gate decides who listens (Kernel spec 4.7, 4.11; kernel review 6, item 4): a capability's business queues are
/// paused while its gate is closed and started when it opens. A durable local queue has no listening agent - Wolverine
/// starts it with the host - so the gate drives it as Wolverine's own <see cref="IListenerCircuit"/>: paused, a
/// message published to it is stored for any node (owner 0) and handled by nobody; started, the durability agent's
/// next recovery hands the stored messages to it.
/// </summary>
/// <param name="runtime">Wolverine's runtime of this process.</param>
/// <param name="businessQueues">The capability's business queues - every queue but the infrastructure's allowlist.</param>
public sealed class ListenerGate(IWolverineRuntime runtime, IReadOnlyList<Uri> businessQueues)
{
    /// <summary>Closed: every business queue paused with no end - a timed pause would restart it by itself.</summary>
    public async Task CloseAsync()
    {
        foreach (var queue in Circuits())
        {
            await queue.PauseAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>Closed at the stop (10.4): what is in flight finishes, then the queues stay paused.</summary>
    public async Task CloseAndDrainAsync()
    {
        foreach (var queue in Circuits())
        {
            await queue.PauseWithDrainAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>Open: every business queue started.</summary>
    public async Task OpenAsync()
    {
        foreach (var queue in Circuits())
        {
            await queue.StartAsync();
        }
    }

    /// <summary>Each business queue's status, as Wolverine reports it.</summary>
    public IReadOnlyList<ListeningStatus> Statuses() => [.. Circuits().Select(queue => queue.Status)];

    private IEnumerable<IListenerCircuit> Circuits() =>
        businessQueues.Select(queue => runtime.Endpoints.FindListenerCircuit(queue)
            ?? throw new InvalidOperationException($"no listener circuit for {queue} - a configuration bug"));
}

/// <summary>
/// Closes the gate as the host starts - registered right after Wolverine's runtime, so it runs after the runtime has
/// built its queues and before anything registered later (the edges) starts.
/// </summary>
public sealed class GateClosedAtStart(ListenerGate gate) : IHostedService
{
    public Task StartAsync(CancellationToken cancellationToken) => gate.CloseAsync();

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}
