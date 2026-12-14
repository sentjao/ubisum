using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>One input for the tests: a device's heartbeat, derived from its batch.</summary>
internal static class Samples
{
    public static readonly Guid DeviceId = new("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d");
    public static readonly MessageId BatchId = Ids.DeviceBatch(DeviceId, 1042);
    public static readonly MessageId HeartbeatId = Ids.Derived(BatchId, "device-connectivity", typeof(Heartbeat).FullName!, 0);

    public sealed record Heartbeat(int Battery);

    public static Message<Heartbeat> Input { get; } = new(
        HeartbeatId, BatchId, BatchId, new DateTimeOffset(2026, 12, 14, 9, 15, 30, 123, TimeSpan.Zero),
        new Actor.Device(DeviceId), new Heartbeat(87));
}
