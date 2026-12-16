namespace Ubisum.Kernel.Lease;

/// <summary>What a round does with the exclusive lock its try took, by the row read under it (Kernel spec 4.11, the lease, item 3).</summary>
public enum ExclusiveRoundAction
{
    /// <summary>No current generation: keeps the lock and leads the first activation.</summary>
    LeadTheFirstActivation = 1,

    /// <summary>An older generation current: keeps the lock and leads the takeover.</summary>
    LeadTheTakeover = 2,

    /// <summary>Its own generation Activating: its leader is gone; keeps the lock, every post-lease step again.</summary>
    LeadAgain = 3,

    /// <summary>Its own generation Active (no other holder): the winner's switch to the shared lock, admitted.</summary>
    SwitchToSharedAndAdmit = 4,

    /// <summary>A newer generation current: releases the lock; stale.</summary>
    ReleaseAndStale = 5,
}
