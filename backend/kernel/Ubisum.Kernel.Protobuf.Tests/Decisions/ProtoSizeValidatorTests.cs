using Google.Protobuf;
using Google.Protobuf.Reflection;

namespace Ubisum.Kernel.Protobuf.Tests;

public class ProtoSizeValidatorTests
{
    private readonly ProtoSizeValidator _validator = new(Known.Descriptor);

    public static TheoryData<string, Known> AtTheBound =>
        new()
        {
            { "nothing set", new Known() },
            { "text", new Known { Text = "abcd" } },
            { "text of two-byte letters", new Known { Text = "éé" } },
            { "an empty text", new Known { Text = "" } },
            { "key", new Known { Key = Bytes(2) } },
            { "blob", new Known { Blob = Bytes(2) } },
            { "an empty blob", new Known { Blob = Bytes(0) } },
            { "numbers", new Known { Numbers = { 0, 65535 } } },
            { "names", new Known { Names = { "abcd", "" } } },
            { "the least value", new Known { Value = int.MinValue } },
            { "the greatest value", new Known { Value = int.MaxValue } },
            { "largest", new Known { Largest = ulong.MaxValue - 1 } },
            { "a field without a bound", new Known { Free = uint.MaxValue } },
            { "children", new Known { Children = { new Known(), new Known() } } },
            { "the oneof's text", new Known { ShortText = "a" } },
        };

    public static TheoryData<Known, string, string> JustPastTheBound =>
        new()
        {
            { new Known { Text = "abcde" }, "text", "string.max_bytes = 4" },
            { new Known { Text = "ééé" }, "text", "string.max_bytes = 4" },
            { new Known { Key = Bytes(1) }, "key", "bytes.len = 2" },
            { new Known { Key = Bytes(3) }, "key", "bytes.len = 2" },
            { new Known { Key = Bytes(0) }, "key", "bytes.len = 2" },
            { new Known { Blob = Bytes(3) }, "blob", "bytes.max_len = 2" },
            { new Known { Numbers = { 1, 2, 3 } }, "numbers", "repeated.max_items = 2" },
            {
                new Known { Numbers = { 1, 65536 } },
                "numbers[1]",
                "repeated.items.uint32.lte = 65535"
            },
            { new Known { Names = { "abcde" } }, "names[0]", "repeated.items.string.max_bytes = 4" },
            { new Known { Value = int.MinValue - 1L }, "value", "sint64.gte = -2147483648" },
            { new Known { Value = int.MaxValue + 1L }, "value", "sint64.lte = 2147483647" },
            {
                new Known { Largest = ulong.MaxValue },
                "largest",
                "uint64.lte = 18446744073709551614"
            },
            { new Known { ShortText = "ab" }, "short_text", "string.max_bytes = 1" },
        };

    [Theory]
    [MemberData(nameof(AtTheBound))]
    public void AValueAtItsBoundPasses(string what, Known message)
    {
        Assert.True(_validator.Validate(message).Count == 0, what);
    }

    [Theory]
    [MemberData(nameof(JustPastTheBound))]
    public void AValueJustPastItsBoundIsNamedByItsPathAndRule(
        Known message,
        string path,
        string rule)
    {
        Assert.Equal([new SizeViolation(path, rule)], _validator.Validate(message));
    }

    [Fact]
    public void EveryViolationIsReturnedAtAnyDepthWithItsPath()
    {
        var broken = new Known { Text = "abcde" };
        var message = new Known
        {
            Key = Bytes(1),
            Child = new Known { Child = broken },
            Children = { new Known(), new Known { Children = { broken } }, broken },
            Branch = broken,
        };

        var violations = _validator.Validate(message);

        Assert.Equal(
            [
                "key",
                "child.child.text",
                "children",
                "children[1].children[0].text",
                "children[2].text",
                "branch.text",
            ],
            violations.Select(violation => violation.Path));
    }

    [Fact]
    public void AViolationNeverHoldsTheValue()
    {
        var violation = Assert.Single(_validator.Validate(new Known { Value = 9876543210 }));

        Assert.DoesNotContain("9876543210", violation.ToString());
    }

    public static TheoryData<string, string> UnknownRules =>
        new()
        {
            { nameof(Pattern), "Pattern.text: string.pattern = ^a$" },
            { nameof(Required), "Required.text: required = True" },
            { nameof(Greater), "Greater.number: uint32.gt = 0" },
            { nameof(ItemPattern), "ItemPattern.texts: repeated.items.string.pattern = ^a$" },
            { nameof(Cel), "Cel.number: cel" },
            { nameof(OnMessage), "OnMessage: cel" },
            { nameof(OnOneof), "OnOneof.body: required" },
            { nameof(OnMap), "OnMap.numbers: a map" },
        };

    [Theory]
    [MemberData(nameof(UnknownRules))]
    public void AnUnknownRuleIsRefusedWhenTheValidatorIsMade(string message, string expected)
    {
        var refused = Assert.Throws<NotSupportedException>(
            () => new ProtoSizeValidator(DescriptorOf(message)));

        Assert.Contains($"ubisum.kernel.protobuf.tests.{expected}", refused.Message);
    }

    [Fact]
    public void EveryUnknownRuleIsNamedAtOnceAlsoDeepInside()
    {
        var refused = Assert.Throws<NotSupportedException>(
            () => new ProtoSizeValidator(Known.Descriptor, Deep.Descriptor));

        Assert.Contains("Deep.text: string.min_bytes = 1; ", refused.Message);
        Assert.Contains("Pattern.text: string.pattern = ^a$", refused.Message);
        Assert.DoesNotContain("max_bytes", refused.Message);
    }

    [Fact]
    public void AMessageNotGivenAtTheStartIsRefused()
    {
        var refused = Assert.Throws<ArgumentException>(() => _validator.Validate(new Pattern()));

        Assert.Contains("ubisum.kernel.protobuf.tests.Pattern", refused.Message);
    }

    private static ByteString Bytes(int length) =>
        ByteString.CopyFrom(new byte[length]);

    private static MessageDescriptor DescriptorOf(string message) =>
        UnknownReflection.Descriptor.FindTypeByName<MessageDescriptor>(message);
}
