namespace Ubisum.Spike.Lease.Tests;

/// <summary>The heartbeat's decision (Kernel spec 4.11, the lease, item 2): what one look at pg_locks means.</summary>
public class LeaseCheckTests
{
    private const int LeaseBackend = 1773;

    [Theory]
    [InlineData(LeaseMode.Shared, "ShareLock")]
    [InlineData(LeaseMode.Exclusive, "ExclusiveLock")]
    public void TheExpectedModeAloneByItsOwnBackendIsTheLeaseHeld(LeaseMode expected, string pgLocksMode)
    {
        var seen = new LeaseObservation(LeaseBackend, [pgLocksMode]);

        Assert.Null(LeaseCheck.FindProblem(expected, LeaseBackend, seen));
    }

    [Fact]
    public void NoLockWhileTheSessionLivesIsTheLeaseLost()
    {
        var seen = new LeaseObservation(LeaseBackend, []);

        Assert.Equal(
            "no lock on key 42, though the session lives",
            LeaseCheck.FindProblem(LeaseMode.Shared, LeaseBackend, seen));
    }

    [Fact]
    public void AnotherBackendIsTheLeaseLostEvenWithTheExpectedMode()
    {
        // A pooler between the replica and the server: the statement ran on a backend that is not the lease's.
        var seen = new LeaseObservation(1801, ["ShareLock"]);

        Assert.Equal(
            "the lease's connection reached backend 1801, not its own 1773 (a pooler in between?)",
            LeaseCheck.FindProblem(LeaseMode.Shared, LeaseBackend, seen));
    }

    [Fact]
    public void TheExclusiveLockLeftAfterTheSwitchIsAnExtraAcquire()
    {
        // The winner's switch took the shared lock but did not release the exclusive one.
        var seen = new LeaseObservation(LeaseBackend, ["ExclusiveLock", "ShareLock"]);

        Assert.Equal(
            "holds ExclusiveLock + ShareLock on key 42, expected only ShareLock",
            LeaseCheck.FindProblem(LeaseMode.Shared, LeaseBackend, seen));
    }

    [Fact]
    public void TheOtherModeAloneIsWrong()
    {
        var seen = new LeaseObservation(LeaseBackend, ["ShareLock"]);

        Assert.Equal(
            "holds ShareLock on key 42, expected only ExclusiveLock",
            LeaseCheck.FindProblem(LeaseMode.Exclusive, LeaseBackend, seen));
    }
}
