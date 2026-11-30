using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Wolverine.Persistence.Durability;
using Wolverine.Runtime;
using Wolverine.Transports;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// The gate decides who listens (Kernel spec 4.7, 4.11; kernel review 6, item 4): a capability's business queues are
/// paused while its gate is closed and started when it opens. A durable local queue has no listening agent - Wolverine
/// starts it with the host - so the gate drives it as Wolverine's own <see cref="IListenerCircuit"/>: paused, a
/// message published to it is stored for any node (owner 0) and handled by nobody; opened, it takes the stored
/// messages at once (<see cref="OpenAsync"/>).
/// </summary>
/// <param name="runtime">Wolverine's runtime of this process.</param>
/// <param name="businessQueues">The capability's business queues - every queue but the infrastructure's allowlist.</param>
/// <param name="logger">Wolverine's recovery step logs through it.</param>
public sealed class ListenerGate(IWolverineRuntime runtime, IReadOnlyList<Uri> businessQueues, ILogger<ListenerGate> logger)
{
    private volatile bool _open;

    /// <summary>
    /// Whether the gate is open - what the runner's check reads before every business handler (<see cref="GateCheck"/>).
    /// Closed from the process's start until <see cref="OpenAsync"/>.
    /// </summary>
    public bool IsOpen => _open;

    /// <summary>Closed: every business queue paused with no end - a timed pause would restart it by itself.</summary>
    public async Task CloseAsync()
    {
        _open = false;
        foreach (var queue in Circuits())
        {
            await queue.PauseAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>Closed at the stop (10.4): what is in flight finishes, then the queues stay paused.</summary>
    public async Task CloseAndDrainAsync()
    {
        _open = false;
        foreach (var queue in Circuits())
        {
            await queue.PauseWithDrainAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>
    /// Open: the runner's check lets messages through, every business queue starts, and each takes at once the messages
    /// waiting for it in the inbox (owner 0) - Wolverine's own recovery step, run when the lease is acquired instead of
    /// at its durability agent's next tick, wherever that agent runs (the author, 30.11: "it is a good idea to trigger the
    /// agent when we need, i.e. when lease was acquired"). The claim is Wolverine's optimistic one
    /// (<c>owner_id = 0</c> in the update), so the agent recovering at the same moment takes none of the same messages.
    /// </summary>
    public async Task OpenAsync()
    {
        _open = true;
        foreach (var (address, queue) in businessQueues.Select(address => (address, Circuit(address))))
        {
            await queue.StartAsync();
            var waiting = new IncomingCount(address, int.MaxValue);
            await new RecoverIncomingMessagesCommand(runtime.Storage, waiting, queue, runtime.Options.Durability, logger)
                .ExecuteAsync(runtime, runtime.Cancellation);
        }
    }

    /// <summary>
    /// A message reached the closed gate through a queue still accepting (the start's window): that queue is paused now,
    /// so that the message, deferred, is handed back to the inbox rather than to the queue again.
    /// </summary>
    public async Task PauseIfAcceptingAsync(Uri queue)
    {
        var circuit = runtime.Endpoints.FindListenerCircuit(queue);
        if (circuit is { Status: ListeningStatus.Accepting })
        {
            await circuit.PauseAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>Each business queue's status, as Wolverine reports it.</summary>
    public IReadOnlyList<ListeningStatus> Statuses() => [.. Circuits().Select(queue => queue.Status)];

    private IEnumerable<IListenerCircuit> Circuits() => businessQueues.Select(Circuit);

    private IListenerCircuit Circuit(Uri queue) =>
        runtime.Endpoints.FindListenerCircuit(queue)
            ?? throw new InvalidOperationException($"no listener circuit for {queue} - a configuration bug");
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
