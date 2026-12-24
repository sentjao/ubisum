using System.Text.Json;
using Orleans.Runtime;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>An exception's status code (Kernel spec 9.2, 9.3 item 1).</summary>
public sealed class ExceptionHttpCodeMapperTests
{
    public static TheoryData<Exception, int> Failures => new()
    {
        { new MalformedEnvelopeException([new BadHeader("a-header", HeaderProblem.Missing)]), 400 },
        { new MalformedBodyException("not the contract's JSON"), 400 },
        { new TransientHandlingException("not ended", new TimeoutException()), 503 },
        { new TimeoutException("no answer to the call in 30 s"), 503 },
        { new SiloUnavailableException("the silo is gone"), 503 },   // an OrleansMessageRejectionException, whose own constructors are internal
        { new JsonException("a stored document cannot be read"), 500 },
        { new InvalidOperationException("a bug"), 500 },
        { new InvalidOperationException("a bug", new TimeoutException()), 500 },
        { new OperationCanceledException(), 500 },
    };

    [Theory]
    [MemberData(nameof(Failures))]
    public void The_type_alone_decides(Exception failure, int expected) =>
        Assert.Equal(expected, ExceptionHttpCodeMapper.ToStatusCode(failure));
}
