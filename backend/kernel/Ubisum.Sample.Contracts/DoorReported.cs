using System.Text.Json.Serialization;

namespace Ubisum.Sample.Contracts;

/// <summary>A body with what a real one has: an enum, a nested type, a list, a field left empty.</summary>
public sealed record DoorReported(Guid DeviceId, DoorState State, IReadOnlyList<DoorReading> Readings, string? Note);

/// <summary>A nested type, which needs nothing of its own to be carried.</summary>
public sealed record DoorReading(DateTimeOffset At, int Millivolts);

public enum DoorState
{
    [JsonStringEnumMemberName("open")] Open = 1,

    [JsonStringEnumMemberName("closed")] Closed = 2,
}
