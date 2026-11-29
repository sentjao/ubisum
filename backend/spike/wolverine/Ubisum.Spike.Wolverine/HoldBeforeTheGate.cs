namespace Ubisum.Spike.Wolverine;

/// <summary>
/// A scenario's hold between a listener's claim and the runner's gate check (kernel review 7, item 6: "a stop exactly
/// between a listener's claim and the runner's gate check") - only in the spike, registered before <see cref="GateCheck"/>
/// when a scenario asks for it.
/// </summary>
public sealed class ClaimHold
{
    private readonly TaskCompletionSource _released = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private int _arrived;

    /// <summary>How many messages the hold keeps now, claimed and not yet at the gate check.</summary>
    public int Arrived => Volatile.Read(ref _arrived);

    /// <summary>Lets every held message go on to the gate check.</summary>
    public void Release() => _released.TrySetResult();

    internal async Task HoldAsync()
    {
        Interlocked.Increment(ref _arrived);
        await _released.Task;
    }
}

/// <summary>Wolverine's middleware convention: the hold, before the gate check.</summary>
public static class HoldBeforeTheGate
{
    public static Task Before(ClaimHold hold) => hold.HoldAsync();
}
