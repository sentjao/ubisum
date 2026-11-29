using Wolverine;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// The runner's gate check (the author, 29.11: "May we block not the job which pushes to the queue, but the one which
/// pops from the queue?" and then "we don't need to return it from the queue. Just to launch handler when the lease has
/// been acquired"): Wolverine middleware before every business handler. While the gate is closed the handler's body
/// never runs, however the message reached the queue - the milliseconds between the queue's construction and its pause
/// at start included, with no timing assumed. The message waits at the gate, held by this process, and its handler runs
/// once the gate opens.
/// </summary>
public static class GateCheck
{
    /// <summary>
    /// Wolverine's middleware convention: called before the handler, its arguments resolved by Wolverine - the
    /// cancellation is the handler's own (the execution timeout and the process's stop).
    /// </summary>
    public static Task Before(ListenerGate gate, CancellationToken cancellation) => gate.WhenOpenAsync(cancellation);
}
