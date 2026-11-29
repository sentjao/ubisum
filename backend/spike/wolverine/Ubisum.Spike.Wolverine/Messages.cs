using Wolverine;

namespace Ubisum.Spike.Wolverine;

/// <summary>A business message of the spike's capability: handled at once.</summary>
public sealed record Ping(int Number);

/// <summary>A business message whose handling waits until the scenario releases it - a message in flight at a drain.</summary>
public sealed record SlowPing(int Number);

/// <summary>The handlers - registered explicitly (<see cref="SpikeHost"/>), not by Wolverine's conventional discovery.</summary>
public static class PingHandler
{
    public static void Handle(Ping ping, Envelope envelope, HandledLog log) => log.Record(ping.Number, envelope.Attempts);

    public static async Task Handle(SlowPing ping, Envelope envelope, HandledLog log, SlowHandling slow)
    {
        log.Started(ping.Number);
        await slow.Released;
        log.Record(ping.Number, envelope.Attempts);
    }
}
