namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The replica's action table (Kernel spec 4.11, the lease, item 3): one row per lock and what is read under it.</summary>
public sealed class RoundDecisionTests
{
    [Theory]
    [InlineData(null, null, ExclusiveRoundAction.LeadTheFirstActivation)]
    [InlineData(Stamps.Older, GenerationState.Active, ExclusiveRoundAction.LeadTheTakeover)]
    [InlineData(Stamps.Older, GenerationState.Activating, ExclusiveRoundAction.LeadTheTakeover)]
    [InlineData(Stamps.Own, GenerationState.Activating, ExclusiveRoundAction.LeadAgain)]
    [InlineData(Stamps.Own, GenerationState.Active, ExclusiveRoundAction.SwitchToSharedAndAdmit)]
    [InlineData(Stamps.Newer, GenerationState.Activating, ExclusiveRoundAction.ReleaseAndStale)]
    [InlineData(Stamps.Newer, GenerationState.Active, ExclusiveRoundAction.ReleaseAndStale)]
    public void Under_the_exclusive_lock(string? stamp, GenerationState? state, ExclusiveRoundAction expected) =>
        Assert.Equal(expected, RoundDecision.UnderExclusive(Current(stamp, state), Stamps.Own));

    [Theory]
    [InlineData(null, null, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.Older, GenerationState.Active, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.Older, GenerationState.Activating, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.Own, GenerationState.Activating, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.Own, GenerationState.Active, SharedRoundAction.KeepAndAdmit)]
    [InlineData(Stamps.Newer, GenerationState.Activating, SharedRoundAction.ReleaseAndStale)]
    [InlineData(Stamps.Newer, GenerationState.Active, SharedRoundAction.ReleaseAndStale)]
    public void Under_the_shared_lock(string? stamp, GenerationState? state, SharedRoundAction expected) =>
        Assert.Equal(expected, RoundDecision.UnderShared(Current(stamp, state), Stamps.Own));

    private static CurrentGeneration? Current(string? stamp, GenerationState? state) =>
        stamp is null ? null : new CurrentGeneration(stamp, state!.Value);
}
