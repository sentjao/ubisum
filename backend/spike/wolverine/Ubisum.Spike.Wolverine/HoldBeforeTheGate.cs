namespace Ubisum.Spike.Wolverine;

/// <summary>
/// A scenario's hold between a listener's claim and the runner's gate check (kernel review 7, item 6: "a stop exactly
/// between a listener's claim and the runner's gate check") - only in the spike. Its middleware is in every business
/// chain, before <see cref="GateCheck"/>, and holds only when a scenario arms it: the chain's shape never depends on a
/// scenario, so the pre-generated handler code (point (5)) is the code that runs. A middleware registered only in some
/// hosts ran silently without it under TypeLoadMode.Static (measured 30.11: the generated class keeps its name).
/// </summary>
/// <param name="armed">True only in a scenario that stops the process between a listener's claim and the gate check.</param>
public sealed class ClaimHold(bool armed)
{
    private readonly TaskCompletionSource _released = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private int _arrived;

    /// <summary>How many messages the hold keeps now, claimed and not yet at the gate check.</summary>
    public int Arrived => Volatile.Read(ref _arrived);

    /// <summary>Lets every held message go on to the gate check.</summary>
    public void Release() => _released.TrySetResult();

    internal async Task HoldAsync()
    {
        if (!armed)
        {
            return;
        }

        Interlocked.Increment(ref _arrived);
        await _released.Task;
    }
}

/// <summary>Wolverine's middleware convention: the hold, before the gate check.</summary>
public static class HoldBeforeTheGate
{
    public static Task Before(ClaimHold hold) => hold.HoldAsync();
}
