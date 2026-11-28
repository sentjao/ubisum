namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// One of the activation's named barriers held by a scenario (13.10): the leader that reaches it waits there
/// until released - or until it is killed, which is what the scenarios do.
/// </summary>
public sealed class HeldBarrier(ActivationBarrier point)
{
    private readonly TaskCompletionSource _reached = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly TaskCompletionSource _released = new(TaskCreationOptions.RunContinuationsAsynchronously);

    /// <summary>What the replica calls at each barrier; it holds only at this one.</summary>
    public Func<ActivationBarrier, CancellationToken, Task> Hook => HoldAsync;

    /// <summary>The leader has reached the barrier and waits there.</summary>
    public Task ReachedAsync() => _reached.Task.WaitAsync(Scene.Patience, CancellationToken.None);

    public void Release() => _released.TrySetResult();

    private async Task HoldAsync(ActivationBarrier barrier, CancellationToken cancellationToken)
    {
        if (barrier != point)
        {
            return;
        }

        _reached.TrySetResult();
        await _released.Task.WaitAsync(cancellationToken);
    }
}
