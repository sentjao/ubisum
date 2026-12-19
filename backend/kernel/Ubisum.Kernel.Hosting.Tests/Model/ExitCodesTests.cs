namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The exit codes are a convention seen in the platform's logs (Kernel spec 4.11, the lease, item 6; the author, 19.12):
/// pinned, so that a change is a decision, not an edit.
/// </summary>
public sealed class ExitCodesTests
{
    [Fact]
    public void The_lost_lease_is_EX_TEMPFAIL() => Assert.Equal(75, ExitCodes.LeaseLost);

    [Fact]
    public void Any_other_end_is_EX_SOFTWARE() => Assert.Equal(70, ExitCodes.Failed);
}
