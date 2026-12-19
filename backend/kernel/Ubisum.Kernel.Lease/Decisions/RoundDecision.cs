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
    public static ExclusiveRoundAction UnderExclusive(CurrentGeneration? current, GenerationStamp ownStamp) =>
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
    public static SharedRoundAction UnderShared(CurrentGeneration? current, GenerationStamp ownStamp) =>
        See(current, ownStamp) switch
        {
            Seen.OwnActive => SharedRoundAction.KeepAndAdmit,
            Seen.Newer => SharedRoundAction.ReleaseAndStale,
            Seen.None or Seen.Older or Seen.OwnActivating => SharedRoundAction.ReleaseAndWait,
            _ => throw new UnreachableException(),
        };

    // The stamps order generations (4.11, "The generation", item 1): newer means deployed later. The author's table
    // (16.12): one row per case; its own generation in any other state cannot be current, so it throws.
    private static Seen See(CurrentGeneration? current, GenerationStamp ownStamp) =>
        current switch
        {
            null => Seen.None,
            { Stamp: var s, State: GenerationState.Activating } when s == ownStamp => Seen.OwnActivating,
            { Stamp: var s, State: GenerationState.Active } when s == ownStamp => Seen.OwnActive,
            { Stamp: var s } when s > ownStamp => Seen.Newer,
            { Stamp: var s } when s < ownStamp => Seen.Older,
            _ => throw new UnreachableException(),
        };
}
