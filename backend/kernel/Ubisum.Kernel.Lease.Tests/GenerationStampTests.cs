namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The stamp (Kernel spec 4.11, "The generation", item 1): parsed as a UTC time, written back byte for byte.</summary>
public sealed class GenerationStampTests
{
    [Fact]
    public void It_is_the_deployments_UTC_time_to_the_tick()
    {
        var stamp = GenerationStamp.Parse("20261216T1957264120001Z");

        Assert.Equal(new DateTime(2026, 12, 16, 19, 57, 26, DateTimeKind.Utc).AddTicks(4_120_001), stamp.Utc);
        Assert.Equal(DateTimeKind.Utc, stamp.Utc.Kind);
    }

    [Theory]
    [InlineData("20261216T1957264120001Z")]
    [InlineData("20270101T0000000000000Z")]
    public void Its_text_comes_back_byte_for_byte(string text) =>
        Assert.Equal(text, GenerationStamp.Parse(text).ToString());

    [Fact]
    public void Newer_means_deployed_later_even_by_one_tick()
    {
        var earlier = GenerationStamp.Parse("20261216T1957264120001Z");
        var later = GenerationStamp.Parse("20261216T1957264120002Z");

        Assert.True(later > earlier);
        Assert.True(earlier < later);
        Assert.True(later.CompareTo(earlier) > 0);
        Assert.Equal(earlier, GenerationStamp.Parse("20261216T1957264120001Z"));
    }

    [Theory]
    [InlineData("2026-12-16T19:57:26Z")]
    [InlineData("20261216T195726Z")]
    [InlineData("20261216T1957264120001")]
    public void Another_format_is_refused(string text) =>
        Assert.Throws<FormatException>(() => GenerationStamp.Parse(text));
}
