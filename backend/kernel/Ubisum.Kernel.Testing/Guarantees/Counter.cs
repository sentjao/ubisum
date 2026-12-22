using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Testing;

/// <summary>The kit's command (Kernel spec 4.4): raise the counter to a value; its goal may be reached already.</summary>
/// <param name="To">The value wanted; over <see cref="CounterDecider.Limit"/> it is refused.</param>
public sealed record RaiseCounter(int To);

/// <summary>The kit's fact: this much was counted.</summary>
/// <param name="By">What the counter moves by; may be negative.</param>
public sealed record Counted(int By);

/// <summary>The counter's one event.</summary>
/// <param name="By">What the counter moved by.</param>
public sealed record CounterMoved(int By);

/// <summary>The kit's codes.</summary>
public enum CounterCode
{
    /// <summary>The counter is at the value or above it: "already so".</summary>
    [JsonStringEnumMemberName("AlreadyReached")] AlreadyReached = 1,

    /// <summary>The value is over the counter's limit: refused.</summary>
    [JsonStringEnumMemberName("OverLimit")] OverLimit = 2,
}
