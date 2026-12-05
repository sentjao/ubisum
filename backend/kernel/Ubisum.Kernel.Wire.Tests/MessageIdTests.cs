using System.Reflection;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// <see cref="MessageId"/> (Kernel spec 2.4): from a <see cref="Guid"/> only by <c>FromStorage</c> — a
/// <c>Guid.NewGuid()</c> cannot become an <c>Id</c> by mistake; the compiler holds it, this test keeps the type that way.
/// </summary>
public class MessageIdTests
{
    [Fact]
    public void There_is_no_public_constructor() =>
        Assert.Empty(typeof(MessageId).GetConstructors(BindingFlags.Public | BindingFlags.Instance));

    [Fact]
    public void Only_FromStorage_makes_one_from_a_Guid() =>
        Assert.Equal(
            [nameof(MessageId.FromStorage)],
            typeof(MessageId).GetMethods(BindingFlags.Public | BindingFlags.Static)
                .Where(method => method.ReturnType == typeof(MessageId)
                                 && method.GetParameters().Any(p => p.ParameterType == typeof(Guid)))
                .Select(method => method.Name));

    [Fact]
    public void A_stored_Id_comes_back_unchanged()
    {
        var stored = Ids.DeviceBatch(Guid.Empty, 1);

        Assert.Equal(stored, MessageId.FromStorage(stored.Value));
    }

    [Fact]
    public void An_empty_stored_Id_is_refused() =>
        Assert.Equal("value", Assert.Throws<ArgumentException>(() => MessageId.FromStorage(Guid.Empty)).ParamName);

    [Fact]
    public void Two_Ids_of_one_input_are_equal() =>
        Assert.Equal(Ids.DeviceBatch(Guid.Empty, 1), Ids.DeviceBatch(Guid.Empty, 1));

    [Fact]
    public void Its_text_crosses_unchanged()
    {
        Assert.True(MessageId.TryParse("0f8fad5b-d9cb-469f-a165-70867728950e", out var id));
        Assert.Equal("0f8fad5b-d9cb-469f-a165-70867728950e", id.ToString());
        Assert.Equal(Guid.Parse("0f8fad5b-d9cb-469f-a165-70867728950e"), id.Value);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("")]
    [InlineData("0F8FAD5B-D9CB-469F-A165-70867728950E")]
    [InlineData("{0f8fad5b-d9cb-469f-a165-70867728950e}")]
    [InlineData("0f8fad5bd9cb469fa16570867728950e")]
    [InlineData(" 0f8fad5b-d9cb-469f-a165-70867728950e")]
    [InlineData("00000000-0000-0000-0000-000000000000")]
    public void Its_text_in_another_form_is_refused(string? value) =>
        Assert.False(MessageId.TryParse(value, out _));
}
