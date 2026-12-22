using System.Text.Json;
using Orleans.Serialization;
using Orleans.Serialization.Invocation;
using Orleans.Serialization.Serializers;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>A grain call between two silos, as bytes (Kernel spec 2.8 path 2): the message, the answer, an exception.</summary>
public sealed class GrainCallBytesTests : IDisposable
{
    private readonly Wire _wire = new();

    public static TheoryData<string> Actors =>
    [
        "person:44444444-4444-4444-8444-444444444444",
        "staff:55555555-5555-4555-8555-555555555555",
        "device:66666666-6666-4666-8666-666666666666",
        "login:77777777-7777-4777-8777-777777777777",
        "system",
    ];

    public static TheoryData<HandlingResult> Answers =>
    [
        new HandlingResult.Done(),
        new HandlingResult.AlreadyDone(),
        new HandlingResult.AlreadySo("already_open"),
        new HandlingResult.Rejected("no_device"),
        new HandlingResult.Quarantined("a bug"),
        new HandlingResult.KeyReused("Ubisum.Sample.Contracts.DoorReported"),
    ];

    public void Dispose() => _wire.Dispose();

    [Fact]
    public void A_message_arrives_with_every_field() =>
        Messages.AssertSame(Messages.Full, _wire.Cross(Messages.Full));

    /// <summary>One form with the internal HTTP calls: letters outside ASCII as they are too.</summary>
    [Fact]
    public void A_body_is_the_json_of_every_other_path()
    {
        var json = JsonSerializer.SerializeToUtf8Bytes(Messages.Body, WireJson.Options);

        Assert.True(_wire.Write(Messages.Full).AsSpan().IndexOf(json) >= 0);
    }

    [Theory]
    [MemberData(nameof(Actors))]
    public void Each_kind_of_actor_arrives(string text)
    {
        Assert.True(UbiHeaderFormat.TryParseActor(text, out var actor));
        var message = Messages.Of(Messages.Body, actor);

        var arrived = _wire.Cross(message);

        Assert.Equal(actor, arrived.Actor);
        Assert.Empty(arrived.ParkedParts);
        Assert.Null(arrived.RequestHash);
    }

    [Fact]
    public void A_body_outside_the_contracts_is_refused() =>
        Assert.Throws<CodecNotFoundException>(
            () => _wire.Write(Messages.Of(new NotAContract(1), Actor.System.Instance)));

    /// <summary>As a grain answers: inside Orleans' own response, which names the declared, abstract type.</summary>
    [Theory]
    [MemberData(nameof(Answers))]
    public void Each_answer_arrives(HandlingResult answer)
    {
        var arrived = _wire.Cross<Response>(Response.FromResult(answer));

        Assert.Equal(answer, arrived.GetResult<HandlingResult>());
    }

    [Fact]
    public void The_answers_tested_are_all_there_are() =>
        Assert.Equal(
            typeof(HandlingResult).GetNestedTypes().Select(type => type.Name).Order(),
            Answers.Select(row => row.Data.GetType().Name).Order());

    [Fact]
    public void A_transient_exception_arrives_with_its_chain_and_the_stacks()
    {
        var thrown = Thrown(() => throw new TransientHandlingException(
            "not ended", Thrown(() => throw new OutsideException("the commit's outcome", Thrown(() => throw new TimeoutException("the socket"))))));

        var arrived = _wire.Cross<Response>(Response.FromException(thrown)).Exception;

        var transient = Assert.IsType<TransientHandlingException>(arrived);
        var outside = Assert.IsType<OutsideException>(transient.InnerException);
        var timeout = Assert.IsType<TimeoutException>(outside.InnerException);
        Assert.Equal(["not ended", "the commit's outcome", "the socket"], [transient.Message, outside.Message, timeout.Message]);
        Assert.All<Exception>([transient, outside, timeout], e => Assert.Contains(nameof(Thrown), e.StackTrace, StringComparison.Ordinal));
    }

    private static Exception Thrown(Action act)
    {
        try
        {
            act();
        }
        catch (Exception thrown)
        {
            return thrown;
        }

        throw new InvalidOperationException("Nothing was thrown.");
    }

    /// <summary>A library's exception, as Npgsql's: outside the namespaces Orleans carries by itself.</summary>
    private sealed class OutsideException(string message, Exception inner) : Exception(message, inner);
}
