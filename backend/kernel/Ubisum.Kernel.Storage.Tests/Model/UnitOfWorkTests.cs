namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The unit of work's marker: the nested check, per async flow (Kernel spec 5.2 items 1, 2, 6).</summary>
public sealed class UnitOfWorkTests
{
    [Fact]
    public void A_unit_of_work_inside_another_is_refused_naming_both()
    {
        using var outer = UnitOfWork.Enter("input A 1");

        var nested = Assert.Throws<NestedUnitOfWorkException>(() => UnitOfWork.Enter("input B 2"));

        Assert.Equal("input A 1", nested.Outer);
        Assert.Equal("input B 2", nested.Inner);
        Assert.Contains("input B 2 began inside the unit of work for input A 1", nested.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void The_marker_is_cleared_when_the_unit_of_work_ends()
    {
        using (UnitOfWork.Enter("input A 1"))
        {
        }

        using var next = UnitOfWork.Enter("input A 2");
    }

    [Fact]
    public async Task The_marker_reaches_what_the_work_awaits_and_starts()
    {
        using var outer = UnitOfWork.Enter("job retention on heartbeats");

        await Task.Yield();
        Assert.Throws<NestedUnitOfWorkException>(() => UnitOfWork.Enter("after an await"));
        await Task.Run(() => Assert.Throws<NestedUnitOfWorkException>(() => UnitOfWork.Enter("on a pool thread")));
    }

    [Fact]
    public async Task Parallel_flows_have_markers_of_their_own()
    {
        using var bothInside = new Barrier(2);
        var cancellation = TestContext.Current.CancellationToken;

        await Task.WhenAll(
            Task.Run(() => StayInside("input A 1", bothInside), cancellation),
            Task.Run(() => StayInside("input B 2", bothInside), cancellation));
    }

    private static void StayInside(string description, Barrier bothInside)
    {
        using var inside = UnitOfWork.Enter(description);
        bothInside.SignalAndWait(TestContext.Current.CancellationToken);
    }
}
