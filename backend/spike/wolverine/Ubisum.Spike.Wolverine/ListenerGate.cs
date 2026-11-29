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
    private readonly Lock _lock = new();
    private TaskCompletionSource _opened = Closed();
    private int _waiting;

    /// <summary>Whether the gate is open. Closed from the process's start until <see cref="OpenAsync"/>.</summary>
    public bool IsOpen => _opened.Task.IsCompleted;

    /// <summary>How many business messages wait at the closed gate now (<see cref="GateCheck"/>).</summary>
    public int Waiting => Volatile.Read(ref _waiting);

    /// <summary>
    /// What the runner's check awaits before every business handler (<see cref="GateCheck"/>): done at once while the
    /// gate is open, otherwise when it opens - or when the handler's own cancellation fires.
    /// </summary>
    public async Task WhenOpenAsync(CancellationToken cancellation)
    {
        var opened = _opened.Task;
        if (opened.IsCompleted)
        {
            return;
        }

        Interlocked.Increment(ref _waiting);
        try
        {
            await opened.WaitAsync(cancellation);
        }
        finally
        {
            Interlocked.Decrement(ref _waiting);
        }
    }

    /// <summary>Closed: every business queue paused with no end - a timed pause would restart it by itself.</summary>
    public async Task CloseAsync()
    {
        Shut();
        foreach (var queue in Circuits())
        {
            await queue.PauseAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>Closed at the stop (10.4): what is in flight finishes, then the queues stay paused.</summary>
    public async Task CloseAndDrainAsync()
    {
        Shut();
        foreach (var queue in Circuits())
        {
            await queue.PauseWithDrainAsync(Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>Open: the messages waiting at the gate go on to their handlers, then every business queue starts.</summary>
    public async Task OpenAsync()
    {
        lock (_lock)
        {
            _opened.TrySetResult();
        }

        foreach (var queue in Circuits())
        {
            await queue.StartAsync();
        }
    }

    private static TaskCompletionSource Closed() => new(TaskCreationOptions.RunContinuationsAsynchronously);

    private void Shut()
    {
        lock (_lock)
        {
            if (_opened.Task.IsCompleted)
            {
                _opened = Closed();
            }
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
