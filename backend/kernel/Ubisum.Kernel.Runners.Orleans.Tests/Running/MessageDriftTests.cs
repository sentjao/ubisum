using System.Collections;
using System.Text.Json;
using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>
/// <see cref="MessageSurrogate{T}"/> repeats the fields of <see cref="Message{T}"/> by hand, so a new property forgotten in
/// it compiles and is lost without an error, in a call inside one process too (Kernel spec 2.8 path 2). Here every
/// property is found by reflection: nobody has to remember the surrogate.
/// </summary>
public sealed class MessageDriftTests : IDisposable
{
    private readonly Wire _wire = new();

    /// <summary>Every property that can be set; a computed one, as <c>IsOrigin</c>, is not carried.</summary>
    public static TheoryData<string> Properties =>
        [.. typeof(Message<DoorReported>).GetProperties().Where(p => p.CanWrite).Select(p => p.Name)];

    public void Dispose() => _wire.Dispose();

    [Theory]
    [MemberData(nameof(Properties))]
    public void No_property_of_a_message_is_lost(string name)
    {
        var property = typeof(Message<DoorReported>).GetProperty(name)!;
        var sent = property.GetValue(Messages.Full);

        var arrived = property.GetValue(_wire.Cross(Messages.Full));

        Assert.True(IsFilled(sent), $"Messages.Full leaves {name} empty, so its loss would not show: fill it there.");
        Assert.True(Text(sent) == Text(arrived), $"{name} is lost or changed: is it in MessageSurrogate and MessageConverter?");
    }

    private static bool IsFilled(object? value) => value switch
    {
        null => false,
        IEnumerable items => items.Cast<object>().Any(),
        ValueType => !value.Equals(Activator.CreateInstance(value.GetType())),
        _ => true,
    };

    /// <summary>By content and in order: a record's own equality takes its lists by reference.</summary>
    private static string Text(object? value) => JsonSerializer.Serialize(value, WireJson.Options);
}
