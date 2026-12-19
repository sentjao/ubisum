using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>How a capability's lease task ends the process (Kernel spec 4.11, the lease, item 6; the author, 19.12).</summary>
public sealed class LeaseEndTests
{
    [Fact]
    public void The_lost_lease_exits_with_75() =>
        Assert.Equal(ExitCodes.LeaseLost, LeaseEnd.ExitCodeOf(new LeaseLostException("lost"), stopping: false));

    [Fact]
    public void A_failed_step_or_a_bug_exits_with_70() =>
        Assert.Equal(ExitCodes.Failed, LeaseEnd.ExitCodeOf(new InvalidOperationException("a step"), stopping: false));

    [Fact]
    public void A_cancellation_outside_the_stop_is_a_bug() =>
        Assert.Equal(ExitCodes.Failed, LeaseEnd.ExitCodeOf(new OperationCanceledException(), stopping: false));

    [Fact]
    public void The_hosts_own_stop_changes_no_exit_code()
    {
        Assert.Null(LeaseEnd.ExitCodeOf(new OperationCanceledException(), stopping: true));
        Assert.Null(LeaseEnd.ExitCodeOf(new LeaseLostException("lost while stopping"), stopping: true));
    }

    [Fact]
    public void A_bug_during_the_stop_still_exits_with_70() =>
        Assert.Equal(ExitCodes.Failed, LeaseEnd.ExitCodeOf(new InvalidOperationException("a bug"), stopping: true));
}
