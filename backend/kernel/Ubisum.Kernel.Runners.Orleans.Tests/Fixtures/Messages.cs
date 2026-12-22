using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>The fixed message of the tests and of the binary sample: every field filled, no two alike.</summary>
internal static class Messages
{
    public static readonly DoorReported Body = new(
        new Guid("66666666-6666-4666-8666-666666666666"),
        DoorState.Open,
        [new DoorReading(At(100), 3710), new DoorReading(At(200), 3695)],
        "дверь");

    public static readonly Message<DoorReported> Full = Of(
        Body, new Actor.Person(new Guid("44444444-4444-4444-8444-444444444444"))) with
    {
        ParkedParts = ["readings[1]"],
        RequestHash = [.. Enumerable.Range(0, 32).Select(i => (byte)i)],
    };

    public static Message<T> Of<T>(T body, Actor actor) =>
        new(
            MessageId.FromStorage(new Guid("11111111-1111-4111-8111-111111111111")),
            MessageId.FromStorage(new Guid("22222222-2222-4222-8222-222222222222")),
            MessageId.FromStorage(new Guid("33333333-3333-4333-8333-333333333333")),
            At(123),
            actor,
            body);

    /// <summary>Every field compared: a record's own equality takes the lists by reference.</summary>
    public static void AssertSame(Message<DoorReported> expected, Message<DoorReported> actual)
    {
        Assert.Equal(expected.Id, actual.Id);
        Assert.Equal(expected.CorrelationId, actual.CorrelationId);
        Assert.Equal(expected.CausationId, actual.CausationId);
        Assert.Equal(expected.ReceivedAt, actual.ReceivedAt);
        Assert.Equal(TimeSpan.Zero, actual.ReceivedAt.Offset);
        Assert.Equal(expected.Actor, actual.Actor);
        Assert.Equal(expected.ParkedParts, actual.ParkedParts);
        Assert.Equal(expected.RequestHash, actual.RequestHash);
        Assert.Equal(expected.Body with { Readings = [] }, actual.Body with { Readings = [] });
        Assert.Equal(expected.Body.Readings, actual.Body.Readings);
    }

    private static DateTimeOffset At(int millisecond) => new(2026, 12, 22, 10, 15, 30, millisecond, TimeSpan.Zero);
}
