using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// One lock on the lease's key, as a handle (Kernel spec 4.11, the lease, item 3; HLD 3.1 principle 12; the author,
/// 28.11: "we need to acquire with try-finally or with IAsyncDisposable which unlocks on destroy, if the lock exists").
/// Taken by a try-function (<see cref="ILeaseSession.TryTakeAsync"/>), released by its disposal — only while the session
/// lives. A method that keeps the lock returns its handle (<see cref="HandOver"/>).
/// <list type="bullet">
/// <item>The session lives and holds the lock: released.</item>
/// <item>The session has ended (a failed call, the lease lost): nothing — the server freed the lock with the session.</item>
/// <item>The session lives but holds no such lock: a bug, logged and not thrown.</item>
/// </list>
/// Disposed twice, it releases once.
/// <para>
/// Not thread-safe: one owner at a time (the author, 15.12: "We don't share an instance, use it within a single
/// thread").
/// </para>
/// </summary>
public sealed class LeaseLock(ILeaseSession session, LeaseMode mode, ILogger log) : IAsyncDisposable
{
    // Released, handed over, or switched: from then on this handle does nothing.
    private bool _done;

    public LeaseMode Mode => mode;

    /// <summary>
    /// The lock passes to a new handle, which the caller keeps and disposes; this one then releases nothing. How a method
    /// that took the lock under <c>await using</c> returns it.
    /// </summary>
    public LeaseLock HandOver()
    {
        ThrowIfDone();
        _done = true;
        return new LeaseLock(session, mode, log);
    }

    /// <summary>
    /// The winner's switch (4.11, the lease, item 3): the shared lock taken, then this exclusive one released — never a
    /// moment without a lock (a session's own exclusive lock does not conflict with its shared try). Returns the shared
    /// lock's handle; this one is then released.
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
            // The release's call failed, and the session ended with it (any failed call ends it): the server freed the lock.
            log.ReleaseFailedDebug(mode, failed);
            return;
        }

        if (!released)
        {
            log.ReleaseFoundNoLockError(mode);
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
