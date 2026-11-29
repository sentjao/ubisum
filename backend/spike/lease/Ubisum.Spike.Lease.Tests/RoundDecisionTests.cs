namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// The replica's action table (Kernel spec 4.11, the lease, item 3): what a round does with the lock its try took
/// and the current generation it read under that lock. One row per case - xUnit's [Theory] with [InlineData] is
/// MSTest's [DataTestMethod] with [DataRow].
/// </summary>
public class RoundDecisionTests
{
    private const string Own = "20261127T1600000000000Z";
    private const string Older = "20261127T1500000000000Z";
    private const string Newer = "20261127T1700000000000Z";

    [Theory]
    [InlineData(LeaseMode.Exclusive, null, null, RoundAction.LeadTheFirstActivation)]
    [InlineData(LeaseMode.Exclusive, Older, "Active", RoundAction.LeadTheTakeover)]
    [InlineData(LeaseMode.Exclusive, Older, "Activating", RoundAction.LeadTheTakeover)]
    [InlineData(LeaseMode.Exclusive, Own, "Activating", RoundAction.LeadAgain)]
    [InlineData(LeaseMode.Exclusive, Own, "Active", RoundAction.SwitchToSharedAndAdmit)]
    [InlineData(LeaseMode.Exclusive, Newer, "Activating", RoundAction.ReleaseAndStale)]
    [InlineData(LeaseMode.Exclusive, Newer, "Active", RoundAction.ReleaseAndStale)]
    [InlineData(LeaseMode.Shared, null, null, RoundAction.ReleaseAndWait)]
    [InlineData(LeaseMode.Shared, Older, "Active", RoundAction.ReleaseAndWait)]
    [InlineData(LeaseMode.Shared, Own, "Activating", RoundAction.ReleaseAndWait)]
    [InlineData(LeaseMode.Shared, Own, "Active", RoundAction.KeepSharedAndAdmit)]
    [InlineData(LeaseMode.Shared, Newer, "Activating", RoundAction.ReleaseAndStale)]
    [InlineData(LeaseMode.Shared, Newer, "Active", RoundAction.ReleaseAndStale)]
    public void TheActionTable(LeaseMode held, string? currentStamp, string? currentState, RoundAction expected)
    {
        var current = currentStamp is null ? null : new CurrentGeneration(currentStamp, currentState!);

        Assert.Equal(expected, RoundDecision.Decide(held, current, Own));
    }
}
