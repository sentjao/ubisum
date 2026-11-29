namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// A replica's heartbeat held before its next check (13.10, the reaper): while frozen, the replica does nothing on
/// its lease's connection - its sessions idle, as in a long GC pause or with its host gone without closing the
/// connection; thawed, the check it held runs at once.
/// </summary>
public sealed class FrozenHeartbeat
{
    private readonly Lock _gate = new();
    private TaskCompletionSource _thawed = Thawed();
    private TaskCompletionSource _reached = new(TaskCreationOptions.RunContinuationsAsynchronously);

    /// <summary>What the replica calls before each check.</summary>
    public Func<CancellationToken, Task> Hook => WaitWhileFrozenAsync;

    /// <summary>The next check waits until <see cref="Thaw"/>.</summary>
    public void Freeze()
    {
        lock (_gate)
        {
            if (_thawed.Task.IsCompleted)
            {
                _thawed = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                _reached = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            }
        }
    }

    /// <summary>The frozen replica has come to its next check and waits there.</summary>
    public Task ReachedAsync()
    {
        lock (_gate)
        {
            return _reached.Task.WaitAsync(Scene.Patience, CancellationToken.None);
        }
    }

    public void Thaw()
    {
        lock (_gate)
        {
            _thawed.TrySetResult();
        }
    }

    private async Task WaitWhileFrozenAsync(CancellationToken cancellationToken)
    {
        Task thawed;
        lock (_gate)
        {
            thawed = _thawed.Task;
            if (!thawed.IsCompleted)
            {
                _reached.TrySetResult();
            }
        }

        await thawed.WaitAsync(cancellationToken);
    }

    private static TaskCompletionSource Thawed()
    {
        var thawed = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        thawed.SetResult();
        return thawed;
    }
}
