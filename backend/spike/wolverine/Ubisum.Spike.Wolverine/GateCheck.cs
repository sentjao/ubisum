using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Wolverine;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine;

/// <summary>A business message reached its capability's closed gate.</summary>
public sealed class GateClosedException(string message) : Exception(message);

/// <summary>
/// The runner's gate check, as the mechanism (the author, 29.11: "May we block not the job which pushes to the
/// queue, but the one which pops from the queue?"): Wolverine middleware before every business handler. While the gate
/// is closed the handler's body never runs, however the message reached the queue - the milliseconds between the
/// queue's construction and its pause at start included, with no timing assumed. The message then goes back to the
/// inbox, unowned (owner 0), and is handled once the gate opens.
/// </summary>
public static class GateCheck
{
    /// <summary>
    /// Wolverine's middleware convention: called before the handler, its arguments resolved from the container. The gate
    /// is the one of the capability whose queue the message came through.
    /// </summary>
    public static void Before(Gates gates, Envelope envelope)
    {
        var queue = QueueOf(envelope);
        if (!gates.For(queue).IsOpen)
        {
            throw new GateClosedException($"{envelope.MessageType} {envelope.Id} reached the closed gate at {queue}");
        }
    }

    /// <summary>
    /// The business queue a message came through: its listener's address - a local queue, or an Azure Service Bus
    /// subscription (whose message carries the topic as its destination) - else its destination.
    /// </summary>
    public static Uri QueueOf(Envelope envelope) =>
        envelope.Listener?.Address
            ?? envelope.Destination
            ?? throw new InvalidOperationException($"{envelope.MessageType} {envelope.Id} without its queue - a bug");

    /// <summary>The spike's own line for a message returned by the gate; its level is the question the spike asks.</summary>
    public const LogLevel ReturnedLevel = LogLevel.Warning;

    /// <summary>
    /// The error policy's action for <see cref="GateClosedException"/>, whatever the attempt: the message's queue paused
    /// if it still accepts, then the message deferred - a paused queue hands a deferred message back to the inbox,
    /// unowned (Wolverine's <c>DurableReceiver.DeferAsync</c>: latched → abandoned → owner 0).
    /// </summary>
    public static async ValueTask ReturnToTheInboxAsync(IWolverineRuntime runtime, IEnvelopeLifecycle lifecycle, Exception _)
    {
        var envelope = lifecycle.Envelope
            ?? throw new InvalidOperationException("a message at the gate without its envelope - a bug");
        var queue = QueueOf(envelope);
        await runtime.Services.GetRequiredService<Gates>().For(queue).PauseIfAcceptingAsync(queue);
        await lifecycle.DeferAsync();
        runtime.Services.GetRequiredService<ILoggerFactory>().CreateLogger(typeof(GateCheck).FullName!).Log(
            ReturnedLevel,
            "{MessageType} {Id} reached the closed gate at {Queue}: back to the inbox, unowned, its queue paused",
            envelope.MessageType,
            envelope.Id,
            queue);
    }
}
