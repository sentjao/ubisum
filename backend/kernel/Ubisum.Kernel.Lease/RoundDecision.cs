using System.Diagnostics;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The replica's action table (Kernel spec 4.11, the lease, item 3): pure functions with a table of unit tests (HLD 3.1
/// principle 12; the author, 28.11: "the internals of the CandidateLoop should be tested, too"), one per lock, so that
/// each returns only the actions its lock allows. When both tries are refused there is nothing to decide: a leader
/// activates, nothing is read without a lock, the next round.
/// </summary>
public static class RoundDecision
{
    private enum Seen
    {
        None,
        Older,
        OwnActivating,
        OwnActive,
        Newer,
    }

    /// <param name="current">The current generation, read under the exclusive lock; null when there is none.</param>
    /// <param name="ownStamp">The replica's own generation's stamp.</param>
    public static ExclusiveRoundAction UnderExclusive(CurrentGeneration? current, string ownStamp) =>
        See(current, ownStamp) switch
        {
            Seen.None => ExclusiveRoundAction.LeadTheFirstActivation,
            Seen.Older => ExclusiveRoundAction.LeadTheTakeover,
            Seen.OwnActivating => ExclusiveRoundAction.LeadAgain,
            Seen.OwnActive => ExclusiveRoundAction.SwitchToSharedAndAdmit,
            Seen.Newer => ExclusiveRoundAction.ReleaseAndStale,
            _ => throw new UnreachableException(),
        };

    /// <param name="current">The current generation, read under the shared lock; null when there is none.</param>
    /// <param name="ownStamp">The replica's own generation's stamp.</param>
    public static SharedRoundAction UnderShared(CurrentGeneration? current, string ownStamp) =>
        See(current, ownStamp) switch
        {
            Seen.OwnActive => SharedRoundAction.KeepAndAdmit,
            Seen.Newer => SharedRoundAction.ReleaseAndStale,
            Seen.None or Seen.Older or Seen.OwnActivating => SharedRoundAction.ReleaseAndWait,
            _ => throw new UnreachableException(),
        };

    // The stamps order generations (4.11, "The generation", item 1): an ordinal comparison of the fixed-width stamp.
    private static Seen See(CurrentGeneration? current, string ownStamp)
    {
        if (current is null)
        {
            return Seen.None;
        }

        if (current.Stamp == ownStamp)
        {
            return current.State switch
            {
                GenerationState.Activating => Seen.OwnActivating,
                GenerationState.Active => Seen.OwnActive,
                _ => throw new UnreachableException(),
            };
        }

        return string.CompareOrdinal(current.Stamp, ownStamp) > 0 ? Seen.Newer : Seen.Older;
    }
}
