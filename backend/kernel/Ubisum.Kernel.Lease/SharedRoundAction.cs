namespace Ubisum.Kernel.Lease;

/// <summary>What a round does with the shared lock its try took, by the row read under it (Kernel spec 4.11, the lease, item 3).</summary>
public enum SharedRoundAction
{
    /// <summary>Its own generation Active: keeps the lock, admitted.</summary>
    KeepAndAdmit = 1,

    /// <summary>A newer generation current: releases the lock; stale.</summary>
    ReleaseAndStale = 2,

    /// <summary>
    /// None, an older one, or its own Activating with no leader (else no shared lock would be granted): releases the
    /// lock, the next round — the exclusive try comes first in it.
    /// </summary>
    ReleaseAndWait = 3,
}
