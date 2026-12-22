using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>What is carried as JSON, and nothing else (Kernel spec 2.8 path 2).</summary>
public sealed class JsonCarriedTests
{
    [Theory]
    [InlineData(typeof(DoorReported))]
    [InlineData(typeof(HandlingResult))]
    [InlineData(typeof(HandlingResult.Rejected))]
    public void A_body_and_the_answer_are(Type type) => Assert.True(JsonCarried.Is(type));

    [Theory]
    [InlineData(typeof(Message<DoorReported>))]
    [InlineData(typeof(MessageId))]
    [InlineData(typeof(NotAContract))]
    [InlineData(typeof(string))]
    public void Any_other_type_is_not(Type type) => Assert.False(JsonCarried.Is(type));
}
