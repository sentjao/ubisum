namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The heartbeat's decision (Kernel spec 4.11, the lease, item 2): held only when the lease's own backend holds exactly
/// the expected mode on the lease's key.
/// </summary>
public sealed class LeaseCheckTests
{
    private const int _own = 1773;

    [Theory]
    [InlineData(LeaseMode.Exclusive, "ExclusiveLock")]
    [InlineData(LeaseMode.Shared, "ShareLock")]
    public void The_expected_mode_alone_on_its_own_backend_is_held(LeaseMode expected, string pgLocksMode) =>
        Assert.Null(LeaseCheck.FindProblem(expected, _own, new LeaseObservation(_own, [pgLocksMode])));

    [Fact]
    public void Another_backend_is_lost_whatever_it_holds() =>
        Assert.Equal(
            "the lease's connection reached backend 1774, not its own 1773 (a pooler in between?)",
            LeaseCheck.FindProblem(LeaseMode.Shared, _own, new LeaseObservation(1774, ["ShareLock"])));

    [Fact]
    public void No_lock_on_a_living_session_is_lost() =>
        Assert.Equal(
            "no lock on the lease's key, though the session lives (expected ShareLock)",
            LeaseCheck.FindProblem(LeaseMode.Shared, _own, new LeaseObservation(_own, [])));

    [Fact]
    public void The_exclusive_lock_left_after_the_switch_is_lost() =>
        Assert.Equal(
            "holds ExclusiveLock + ShareLock on the lease's key, expected only ShareLock",
            LeaseCheck.FindProblem(LeaseMode.Shared, _own, new LeaseObservation(_own, ["ExclusiveLock", "ShareLock"])));

    [Fact]
    public void The_other_mode_alone_is_lost() =>
        Assert.Equal(
            "holds ShareLock on the lease's key, expected only ExclusiveLock",
            LeaseCheck.FindProblem(LeaseMode.Exclusive, _own, new LeaseObservation(_own, ["ShareLock"])));
}
