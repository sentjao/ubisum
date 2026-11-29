using System.Diagnostics;

namespace Ubisum.Spike.Lease;

/// <summary>What a round of the candidate loop does with the lock its try took and the row it read under that lock.</summary>
public enum RoundAction
{
    /// <summary>The exclusive lock, no current generation: keeps it and leads the first activation.</summary>
    LeadTheFirstActivation,

    /// <summary>The exclusive lock, an older generation current: keeps it and leads the takeover.</summary>
    LeadTheTakeover,

    /// <summary>The exclusive lock, its own generation Activating: its leader is gone; keeps it, the steps again.</summary>
    LeadAgain,

    /// <summary>The exclusive lock, its own generation Active (a restarted replica, no other holder): the winner's switch, admitted.</summary>
    SwitchToSharedAndAdmit,

    /// <summary>The shared lock, its own generation Active: keeps it, admitted.</summary>
    KeepSharedAndAdmit,

    /// <summary>Either lock, a newer generation current: releases it; stale - holds nothing, waits to be stopped.</summary>
    ReleaseAndStale,

    /// <summary>The shared lock, no current, an older one or its own Activating: releases it, the next round.</summary>
    ReleaseAndWait,
}

/// <summary>
/// The replica's action table (Kernel spec 4.11, the lease, item 3) - a pure function with a table of unit tests
/// (HLD 3.1 principle 12; the author, 28.11: "the internals of the CandidateLoop should be tested, too"). The
/// orchestration around it - the tries, the releases, the reports - is <see cref="CandidateLoop"/>. When both tries
/// are refused there is nothing to decide: a leader activates, nothing is read without a lock, the next round.
/// </summary>
public static class RoundDecision
{
    private enum Seen { None, Older, OwnActivating, OwnActive, Newer }

    /// <param name="held">The lock the round's try took: the exclusive one, else the shared one.</param>
    /// <param name="current">The current generation, read under that lock; null when there is none.</param>
    /// <param name="ownStamp">The replica's own generation's stamp.</param>
    public static RoundAction Decide(LeaseMode held, CurrentGeneration? current, string ownStamp) =>
        (held, See(current, ownStamp)) switch
        {
            (_, Seen.Newer) => RoundAction.ReleaseAndStale,
            (LeaseMode.Exclusive, Seen.None) => RoundAction.LeadTheFirstActivation,
            (LeaseMode.Exclusive, Seen.Older) => RoundAction.LeadTheTakeover,
            (LeaseMode.Exclusive, Seen.OwnActivating) => RoundAction.LeadAgain,
            (LeaseMode.Exclusive, Seen.OwnActive) => RoundAction.SwitchToSharedAndAdmit,
            (LeaseMode.Shared, Seen.OwnActive) => RoundAction.KeepSharedAndAdmit,
            (LeaseMode.Shared, _) => RoundAction.ReleaseAndWait,
            _ => throw new UnreachableException(),
        };

    // The stamps order generations (4.11, "The generation", item 1): ordinal comparison of the fixed-width stamp.
    private static Seen See(CurrentGeneration? current, string ownStamp) =>
        current switch
        {
            null => Seen.None,
            _ when current.Stamp == ownStamp => current.State == "Active" ? Seen.OwnActive : Seen.OwnActivating,
            _ when string.CompareOrdinal(current.Stamp, ownStamp) > 0 => Seen.Newer,
            _ => Seen.Older,
        };
}
