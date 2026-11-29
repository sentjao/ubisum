namespace Ubisum.Spike.Lease;

/// <summary>
/// One lock on the lease's key, as a handle (Kernel spec 4.11, the lease, item 3; HLD 3.1 principle 12; the author,
/// 28.11: "we need to acquire with try-finally or with IAsyncDisposable which unlocks on destroy, if the lock
/// exists"). Taken by a try-function (<see cref="ILeaseSession.TryTakeAsync"/>), released by its disposal - only
/// while the session lives. A method that keeps the lock returns its handle (<see cref="HandOver"/>).
/// <list type="bullet">
/// <item>The session lives and holds the lock: released.</item>
/// <item>The session has ended (a failed call, the lease lost, the kill): nothing - the server freed the lock with
/// the session.</item>
/// <item>The session lives but holds no such lock: a bug, reported loudly in the journal and not thrown - a throw
/// from a disposal would replace the exception being handled.</item>
/// </list>
/// Disposed twice, it releases once.
/// </summary>
public sealed class LeaseLock(ILeaseSession session, LeaseMode mode, Journal journal) : IAsyncDisposable
{
    // Released, handed over, or switched: from then on this handle does nothing.
    private bool _done;

    public LeaseMode Mode => mode;

    /// <summary>
    /// The lock passes to a new handle, which the caller keeps and disposes; this one then releases nothing. How a
    /// method that took the lock under <c>await using</c> returns it.
    /// </summary>
    public LeaseLock HandOver()
    {
        ThrowIfDone();
        _done = true;
        return new LeaseLock(session, mode, journal);
    }

    /// <summary>
    /// The winner's switch (4.11, the lease, item 3): the shared lock taken, then this exclusive one released - never
    /// a moment without a lock (a session's own exclusive lock does not conflict with its shared try). Returns the
    /// shared lock's handle; this one is then released.
    /// </summary>
    public async Task<LeaseLock> SwitchToSharedAsync(CancellationToken cancellationToken)
    {
        if (mode != LeaseMode.Exclusive)
        {
            throw new InvalidOperationException("only the exclusive lock switches to shared - a bug");
        }

        ThrowIfDone();
        var shared = await session.TryTakeAsync(LeaseMode.Shared, cancellationToken)
            ?? throw new InvalidOperationException("the shared try failed while this session held the exclusive lock - a bug");
        await DisposeAsync();
        return shared;
    }

    public async ValueTask DisposeAsync()
    {
        if (_done)
        {
            return;
        }

        _done = true;
        if (!session.IsOpen)
        {
            return;
        }

        bool released;
        try
        {
            released = await session.ReleaseAsync(mode, CancellationToken.None);
        }
        catch (Exception failed)
        {
            // The release's call failed, and the session ended with it (any failed call ends it): the server freed
            // the lock. Said, not thrown.
            journal.Note($"the release of the {mode} lock failed ({failed.GetType().Name}: {failed.Message}); the session ended with it");
            return;
        }

        if (!released)
        {
            journal.Report(
                ReplicaEventKind.Bug,
                $"BUG: released the {mode} lock on key {LeaseSession.LeaseKey}, but this session held none");
        }
    }

    private void ThrowIfDone()
    {
        if (_done)
        {
            throw new InvalidOperationException($"the {mode} lock's handle was already released or handed over - a bug");
        }
    }
}
