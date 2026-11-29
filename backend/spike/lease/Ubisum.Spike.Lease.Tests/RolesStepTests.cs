namespace Ubisum.Spike.Lease.Tests;

/// <summary>The roles step's comparison of the frozen function (Kernel spec 4.11, the reaper, item 6; 5.7) - a pure function.</summary>
public class RolesStepTests
{
    private static readonly string Body = RolesStep.BodyOf(RolesStep.ReaperText());

    private static RolesStep.CatalogFunction Ours() =>
        new(RolesStep.ReaperArguments, RolesStep.ReaperResult, "plpgsql", SecurityDefiner: false, Body);

    [Fact]
    public void ExactlyOursIsNoDifference() => Assert.Null(RolesStep.FindDifference(Ours(), Body));

    [Fact]
    public void OneSpaceInTheBodyIsADifference() =>
        Assert.Equal(
            "its body differs from the Kernel's text",
            RolesStep.FindDifference(Ours() with { Body = Body.Replace("\nBEGIN\n", "\nBEGIN \n", StringComparison.Ordinal) }, Body));

    [Fact]
    public void SecurityDefinerIsADifference() =>
        Assert.Equal(
            "it is SECURITY DEFINER, not SECURITY INVOKER",
            RolesStep.FindDifference(Ours() with { SecurityDefiner = true }, Body));

    [Fact]
    public void OtherArgumentNamesAreADifference() =>
        Assert.StartsWith("its arguments are (s interval, m text)", RolesStep.FindDifference(Ours() with { Arguments = "s interval, m text" }, Body));

    [Fact]
    public void TheBodyIsWhatLiesBetweenTheTwoBodyQuotes()
    {
        Assert.StartsWith("\nDECLARE\n", Body, StringComparison.Ordinal);
        Assert.EndsWith("\nEND\n", Body, StringComparison.Ordinal);
    }

    [Fact]
    public void TheTextHasNoCarriageReturn() => Assert.DoesNotContain('\r', RolesStep.ReaperText());
}
