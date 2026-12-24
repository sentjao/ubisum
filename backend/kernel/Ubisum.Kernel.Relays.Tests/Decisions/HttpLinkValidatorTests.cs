using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>The links a host does not start with (Kernel spec 1.10, 6.6).</summary>
public sealed class HttpLinkValidatorTests
{
    [Fact]
    public void Links_of_different_paths_are_accepted() =>
        Assert.Empty(HttpLinkValidator.Validate([Link("/device/batch"), Link("/device/batches"), Link("/internals")]));

    [Fact]
    public void No_links_at_all_are_accepted() => Assert.Empty(HttpLinkValidator.Validate([]));

    [Theory]
    [InlineData("")]
    [InlineData("/")]
    [InlineData("device/batch")]
    [InlineData("/device/batch/")]
    [InlineData("/devices/{deviceId}")]
    [InlineData("/device/*")]
    public void A_path_is_fixed_words(string path) =>
        Assert.Equal(
            [$"The link \"{path}\" of doors: a path is fixed words after a \"/\", as \"/device/batch\" (Kernel spec 1.10)"],
            HttpLinkValidator.Validate([Link(path)]));

    [Theory]
    [InlineData("/internal")]
    [InlineData("/internal/device/batch")]
    [InlineData("/Internal/device/batch")]
    public void The_prefix_is_never_written(string path) =>
        Assert.Equal(
            [$"The link \"{path}\" of doors: a path is written without \"/internal\", which the Kernel adds (Kernel spec 1.10)"],
            HttpLinkValidator.Validate([Link(path)]));

    [Theory]
    [InlineData(0, "the current version of DoorReported is 0; versions go from 1 (Kernel spec 6.6)")]
    [InlineData(2, "the current version of DoorReported is 2, and version 1 has no Up step (Kernel spec 6.6)")]
    public void Only_version_1_starts_until_the_Up_steps_come(int current, string refusal) =>
        Assert.Equal(
            [$"The link \"/doors/report\" of doors: {refusal}"],
            HttpLinkValidator.Validate([Link("/doors/report", current: current)]));

    /// <summary>The routing does not tell the two apart, and would answer each call with 500.</summary>
    [Fact]
    public void Two_equal_paths_are_refused_over_all_the_capabilities_whatever_the_case() =>
        Assert.Equal(
            ["Two links have one path, \"/doors/report\", in doors and windows: a path leads to one grain's method (Kernel spec 1.10)"],
            HttpLinkValidator.Validate([Link("/doors/report"), Link("/doors/ask"), Link("/Doors/Report", capability: "windows")]));

    /// <summary>One start shows them all.</summary>
    [Fact]
    public void Every_error_is_found_at_once() =>
        Assert.Equal(
            [
                "The link \"doors\" of doors: a path is fixed words after a \"/\", as \"/device/batch\" (Kernel spec 1.10)",
                "The link \"doors\" of doors: the current version of DoorReported is 0; versions go from 1 (Kernel spec 6.6)",
                "Two links have one path, \"/a\", in doors: a path leads to one grain's method (Kernel spec 1.10)",
                "Two links have one path, \"/b\", in doors: a path leads to one grain's method (Kernel spec 1.10)",
            ],
            HttpLinkValidator.Validate([Link("doors", current: 0), Link("/a"), Link("/b"), Link("/a"), Link("/b")]));

    private static HttpLink Link(string path, string capability = "doors", int current = 1) =>
        new(capability, path, current, typeof(DoorReported), (_, _, _) => throw new InvalidOperationException("no relay is made here"));
}
