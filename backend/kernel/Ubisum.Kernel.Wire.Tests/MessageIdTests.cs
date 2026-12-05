using System.Reflection;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// <see cref="MessageId"/> (Kernel spec 2.4): no public way from a <see cref="Guid"/> — a <c>Guid.NewGuid()</c> cannot
/// become an <c>Id</c> by mistake; the compiler holds it, this test keeps the type that way.
/// </summary>
public class MessageIdTests
{
    [Fact]
    public void There_is_no_public_constructor() =>
        Assert.Empty(typeof(MessageId).GetConstructors(BindingFlags.Public | BindingFlags.Instance));

    [Fact]
    public void No_public_member_makes_one_from_a_Guid() =>
        Assert.DoesNotContain(
            typeof(MessageId).GetMethods(BindingFlags.Public | BindingFlags.Static),
            method => method.ReturnType == typeof(MessageId) && method.GetParameters().Any(p => p.ParameterType == typeof(Guid)));

    [Fact]
    public void Two_Ids_of_one_input_are_equal() =>
        Assert.Equal(Ids.DeviceBatch(Guid.Empty, 1), Ids.DeviceBatch(Guid.Empty, 1));

    [Fact]
    public void Its_text_is_the_GUID_s_lowercase_D() =>
        Assert.Equal("0f8fad5b-d9cb-469f-a165-70867728950e",
            MessageId.Received(Guid.Parse("0F8FAD5B-D9CB-469F-A165-70867728950E")).ToString());
}
