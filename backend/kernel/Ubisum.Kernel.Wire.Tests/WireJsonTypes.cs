using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>A contract enum: member 0 is <c>Unknown</c> (Kernel spec 6.2), one member renamed on the wire.</summary>
public enum Reason
{
    Unknown = 0,
    Stolen = 1,
    FalseAlarm = 2,

    [JsonStringEnumMemberName("lost-and-found")]
    LostAndFound = 3,
}

/// <summary>An internal enum, without <c>Unknown = 0</c>: not tolerant.</summary>
public enum Phase
{
    Idle = 0,
    Busy = 1,
}

[Flags]
public enum Rights
{
    None = 0,
    Read = 1,
    Write = 2,
}

/// <summary>A contract with a field of every kind; every property nullable (6.13).</summary>
public sealed record SampleMessage
{
    public Guid? Id { get; init; }
    public string? Text { get; init; }
    public string? Missing { get; init; }
    public int? Count { get; init; }
    public long? Big { get; init; }
    public decimal? Amount { get; init; }
    public bool? Flag { get; init; }
    public DateTimeOffset? At { get; init; }
    public Reason? Reason { get; init; }
    public Reason? Renamed { get; init; }
    public Reason? NoReason { get; init; }
    public IReadOnlyList<Reason>? Reasons { get; init; }
    public SampleNested? Nested { get; init; }
    public IReadOnlyDictionary<Reason, int>? Counts { get; init; }
}

public sealed record SampleNested
{
    public string? Name { get; init; }
    public Reason? Reason { get; init; }
}

public sealed record WithPhase
{
    public Phase? Phase { get; init; }
}

public sealed record WithRights
{
    public Rights? Rights { get; init; }
}

/// <summary>Two members whose JSON names differ only in case: both are <c>"ok"</c>.</summary>
public enum Clash
{
    Unknown = 0,
    Ok = 1,
    OK = 2,
}

/// <summary>An alias: two members with one value.</summary>
public enum Alias
{
    Unknown = 0,
    Current = 1,
    Old = 1,
}
