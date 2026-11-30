using System.Reflection;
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

    /// <summary>The capability's business queues, which this gate alone opens and closes.</summary>
    public IReadOnlyList<Uri> Queues => businessQueues;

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
    /// waiting for it in the inbox (owner 0) - Wolverine's recovery step, run when the lease is acquired instead of at
    /// its durability agent's next tick, wherever that agent runs (the author, 30.11: "it is a good idea to trigger the
    /// agent when we need, i.e. when lease was acquired"). The claim is Wolverine's optimistic one (<c>owner_id = 0</c>
    /// in the update), so an agent recovering at the same moment takes none of the same messages.
    /// <para>
    /// From every store of the process, not only the capability's own: a message from another capability's handler is
    /// written by that handler's transaction into the sender's inbox, in the sender's database (spike 58, step 3 - X → Y:
    /// Y's message waits in X's database). And each store's step run to its end before the next one: Wolverine runs one
    /// recovery per queue at a time, whatever the store (its recovery lanes, GH-5587, keyed by the destination alone),
    /// and skips a second store's recovery for the same queue while the first one runs - the second store's messages
    /// then wait for its agent's next tick (measured: 6.7 s). Without lanes the command recovers in line
    /// (<see cref="WithoutLanes"/>).
    /// </para>
    /// </summary>
    public async Task OpenAsync()
    {
        _open = true;
        var stores = await runtime.Stores.FindAllAsync();
        foreach (var (address, queue) in businessQueues.Select(address => (address, Circuit(address))))
        {
            await queue.StartAsync();
            foreach (var store in stores)
            {
                var waiting = new IncomingCount(address, int.MaxValue);
                await new RecoverIncomingMessagesCommand(store, waiting, queue, runtime.Options.Durability, logger)
                    .ExecuteAsync(WithoutLanes.Runtime, runtime.Cancellation);
            }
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
/// The runtime given to Wolverine's <c>RecoverIncomingMessagesCommand</c> so that it recovers in line, to its end: the
/// command uses its runtime only to find the recovery lanes (<c>DestinationRecovery.LanesFor</c>: <c>runtime as
/// WolverineRuntime</c>) and, finding none, recovers at once (WolverineFx 6.66.0). Every call on this stand-in throws:
/// if a later Wolverine uses the runtime there for anything else, the gate's opening fails loudly instead of quietly
/// losing the in-line recovery.
/// </summary>
public class WithoutLanes : DispatchProxy
{
    public static readonly IWolverineRuntime Runtime = Create<IWolverineRuntime, WithoutLanes>();

    protected override object? Invoke(MethodInfo? targetMethod, object?[]? args) =>
        throw new NotSupportedException(
            $"Wolverine's recovery command called IWolverineRuntime.{targetMethod?.Name} - the gate's in-line recovery must be revisited");
}

/// <summary>
/// Every capability's gate in this process - one per capability, each opened by its own lease (4.11) - and which gate a
/// business queue belongs to.
/// </summary>
public sealed class Gates(IEnumerable<ListenerGate> gates)
{
    private readonly IReadOnlyList<ListenerGate> _gates = [.. gates];

    public IReadOnlyList<ListenerGate> All => _gates;

    /// <summary>The gate of the capability whose business queue this is.</summary>
    public ListenerGate For(Uri queue) =>
        _gates.SingleOrDefault(gate => gate.Queues.Contains(queue))
            ?? throw new InvalidOperationException($"{queue} belongs to no capability's gate - a configuration bug");
}

/// <summary>
/// Closes every gate as the host starts - registered right after Wolverine's runtime, so it runs after the runtime has
/// built its queues and before anything registered later (the edges) starts.
/// </summary>
public sealed class GateClosedAtStart(Gates gates) : IHostedService
{
    public async Task StartAsync(CancellationToken cancellationToken)
    {
        foreach (var gate in gates.All)
        {
            await gate.CloseAsync();
        }
    }

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}
