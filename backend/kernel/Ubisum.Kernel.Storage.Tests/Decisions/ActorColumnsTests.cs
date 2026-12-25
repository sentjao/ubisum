using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The actor in the processed table (Kernel spec 4.5): its kind written as <c>ubi-actor</c> writes it, so the two
/// forms never part.
/// </summary>
public sealed class ActorColumnsTests
{
    private static readonly Guid _someone = new("0c9b8a7f-6e5d-4c3b-8a19-f8e7d6c5b4a3");

    public static TheoryData<Actor> Actors =>
    [
        new Actor.Person(_someone),
        new Actor.Staff(_someone),
        new Actor.Device(_someone),
        Actor.Login.Of("https://securetoken.google.com/ubisum", "uid-1"),
        Actor.System.Instance,
    ];

    [Theory]
    [MemberData(nameof(Actors))]
    public void The_columns_say_what_the_header_says(Actor actor)
    {
        var (type, id) = ActorColumns.Of(actor);

        var header = id is { } guid ? $"{type}:{guid:D}" : type;
        Assert.Equal(UbiHeaderFormat.FormatActor(actor), header);
    }

    [Fact]
    public void The_system_has_no_id() => Assert.Equal(("system", null), ActorColumns.Of(Actor.System.Instance));
}
