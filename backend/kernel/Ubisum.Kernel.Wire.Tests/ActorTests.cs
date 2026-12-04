namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// C# does not check that a switch covers every kind of a closed hierarchy, so this test finds every kind by
/// reflection: a kind added to <see cref="Actor"/> and forgotten in the wire form fails here (Kernel spec 2.3).
/// </summary>
public class ActorTests
{
    private static readonly Guid SomeId = Guid.Parse("0f8fad5b-d9cb-469f-a165-70867728950e");

    public static TheoryData<Type> Kinds => [.. typeof(Actor).GetNestedTypes().Where(t => t.IsSubclassOf(typeof(Actor)))];

    [Fact]
    public void There_are_the_five_kinds_of_the_spec() =>
        Assert.Equal(
            ["Device", "Login", "Person", "Staff", "System"],
            Kinds.Select(row => row.Data.Name).Order());

    [Fact]
    public void Every_actor_kind_is_nested_in_Actor() =>
        Assert.All(
            typeof(Actor).Assembly.GetTypes().Where(t => t.IsSubclassOf(typeof(Actor))),
            kind => Assert.Equal(typeof(Actor), kind.DeclaringType));

    [Theory]
    [MemberData(nameof(Kinds))]
    public void Every_kind_crosses_the_wire_unchanged(Type kind)
    {
        var actor = Sample(kind);

        Assert.True(UbiHeaderFormat.TryParseActor(UbiHeaderFormat.FormatActor(actor), out var parsed));
        Assert.Equal(actor, parsed);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("")]
    [InlineData("System")]
    [InlineData("system:0f8fad5b-d9cb-469f-a165-70867728950e")]
    [InlineData("person")]
    [InlineData("person:")]
    [InlineData("Person:0f8fad5b-d9cb-469f-a165-70867728950e")]
    [InlineData("owner:0f8fad5b-d9cb-469f-a165-70867728950e")]
    [InlineData("person:0F8FAD5B-D9CB-469F-A165-70867728950E")]
    [InlineData("person: 0f8fad5b-d9cb-469f-a165-70867728950e")]
    public void An_actor_in_another_form_is_refused(string? value) =>
        Assert.False(UbiHeaderFormat.TryParseActor(value, out _));

    [Fact]
    public void Actors_are_equal_by_kind_and_id()
    {
        Assert.Equal<Actor>(new Actor.Person(SomeId), new Actor.Person(SomeId));
        Assert.NotEqual<Actor>(new Actor.Person(SomeId), new Actor.Staff(SomeId));
    }

    private static Actor Sample(Type kind) =>
        kind == typeof(Actor.System)
            ? Actor.System.Instance
            : (Actor)Activator.CreateInstance(kind, SomeId)!;
}
