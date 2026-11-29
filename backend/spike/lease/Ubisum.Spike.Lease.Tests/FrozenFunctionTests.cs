namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// The comparison the roles step makes of the frozen function (Kernel spec 4.11, the reaper, item 6; 5.7) - a pure
/// function, beside the function's text in <see cref="Reaper"/>.
/// </summary>
public class FrozenFunctionTests
{
    private static readonly string Body = Reaper.BodyOf(Reaper.Text);

    private static CatalogFunction Ours() =>
        new(Reaper.Arguments, Reaper.Result, "plpgsql", SecurityDefiner: false, Body);

    [Fact]
    public void ExactlyOursIsNoDifference() => Assert.Null(Reaper.FindDifference(Ours(), Body));

    [Fact]
    public void OneSpaceInTheBodyIsADifference() =>
        Assert.Equal(
            "its body differs from the Kernel's text",
            Reaper.FindDifference(Ours() with { Body = Body.Replace("\nBEGIN\n", "\nBEGIN \n", StringComparison.Ordinal) }, Body));

    [Fact]
    public void SecurityDefinerIsADifference() =>
        Assert.Equal(
            "it is SECURITY DEFINER, not SECURITY INVOKER",
            Reaper.FindDifference(Ours() with { SecurityDefiner = true }, Body));

    [Fact]
    public void OtherArgumentNamesAreADifference() =>
        Assert.StartsWith("its arguments are (s interval, m text)", Reaper.FindDifference(Ours() with { Arguments = "s interval, m text" }, Body));

    [Fact]
    public void TheBodyIsWhatLiesBetweenTheTwoBodyQuotes()
    {
        Assert.StartsWith("\nDECLARE\n", Body, StringComparison.Ordinal);
        Assert.EndsWith("\nEND\n", Body, StringComparison.Ordinal);
    }

    [Fact]
    public void TheTextHasNoCarriageReturn() => Assert.DoesNotContain('\r', Reaper.Text);
}
