namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The replica's action table (Kernel spec 4.11, the lease, item 3): one row per lock and what is read under it.</summary>
public sealed class RoundDecisionTests
{
    [Theory]
    [InlineData(null, null, ExclusiveRoundAction.LeadTheFirstActivation)]
    [InlineData(Stamps.OlderText, GenerationState.Active, ExclusiveRoundAction.LeadTheTakeover)]
    [InlineData(Stamps.OlderText, GenerationState.Activating, ExclusiveRoundAction.LeadTheTakeover)]
    [InlineData(Stamps.OwnText, GenerationState.Activating, ExclusiveRoundAction.LeadAgain)]
    [InlineData(Stamps.OwnText, GenerationState.Active, ExclusiveRoundAction.SwitchToSharedAndAdmit)]
    [InlineData(Stamps.NewerText, GenerationState.Activating, ExclusiveRoundAction.ReleaseAndStale)]
    [InlineData(Stamps.NewerText, GenerationState.Active, ExclusiveRoundAction.ReleaseAndStale)]
    public void Under_the_exclusive_lock(string? stamp, GenerationState? state, ExclusiveRoundAction expected) =>
        Assert.Equal(expected, RoundDecision.UnderExclusive(Current(stamp, state), Stamps.Own));

    [Theory]
    [InlineData(null, null, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.OlderText, GenerationState.Active, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.OlderText, GenerationState.Activating, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.OwnText, GenerationState.Activating, SharedRoundAction.ReleaseAndWait)]
    [InlineData(Stamps.OwnText, GenerationState.Active, SharedRoundAction.KeepAndAdmit)]
    [InlineData(Stamps.NewerText, GenerationState.Activating, SharedRoundAction.ReleaseAndStale)]
    [InlineData(Stamps.NewerText, GenerationState.Active, SharedRoundAction.ReleaseAndStale)]
    public void Under_the_shared_lock(string? stamp, GenerationState? state, SharedRoundAction expected) =>
        Assert.Equal(expected, RoundDecision.UnderShared(Current(stamp, state), Stamps.Own));

    private static CurrentGeneration? Current(string? stamp, GenerationState? state) =>
        stamp is null ? null : new CurrentGeneration(GenerationStamp.Parse(stamp), state!.Value);
}
