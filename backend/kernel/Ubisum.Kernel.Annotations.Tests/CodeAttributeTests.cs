using System.Reflection;
using Ubisum.Kernel.Annotations;

namespace Ubisum.Kernel.Annotations.Tests;

public class CodeAttributeTests
{
    [Theory]
    [InlineData(1)]
    [InlineData(16)]
    [InlineData(255)]
    public void A_code_keeps_its_length(byte maxLength) =>
        Assert.Equal(maxLength, new CodeAttribute(maxLength).MaxLength);

    [Fact]
    public void A_code_of_length_zero_is_refused() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => new CodeAttribute(0));

    [Fact]
    public void A_code_is_read_from_its_property() =>
        Assert.Equal((byte)16, CodeOf(nameof(Sample.FirmwareVersion))!.MaxLength);

    [Fact]
    public void The_first_test_that_reads_a_code_of_length_zero_fails() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => CodeOf(nameof(Sample.Empty)));

    private static CodeAttribute? CodeOf(string property) =>
        typeof(Sample).GetProperty(property)!.GetCustomAttribute<CodeAttribute>();

    private sealed class Sample
    {
        [Code(16)] public string FirmwareVersion { get; init; } = "";
        [Code(0)] public string Empty { get; init; } = "";
    }
}
