using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

internal static class Messages
{
    private static uint _batch;

    /// <summary>A message of a device of its own, so of a grain of its own; the note tells the grain what to answer.</summary>
    public static Message<DoorReported> Reported(string? note = null)
    {
        var deviceId = Guid.NewGuid();
        var id = Ids.DeviceBatch(deviceId, Interlocked.Increment(ref _batch));
        var at = new DateTimeOffset(2026, 12, 24, 9, 15, 30, 123, TimeSpan.Zero);
        return new Message<DoorReported>(
            id, id, id, at, new Actor.Device(deviceId), new DoorReported(deviceId, DoorState.Open, [new DoorReading(at, 3710)], note));
    }
}
