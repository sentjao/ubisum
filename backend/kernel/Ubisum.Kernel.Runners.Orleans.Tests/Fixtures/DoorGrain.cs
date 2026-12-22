using Orleans;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>A grain as a relay calls it: one message in, the runner's answer out.</summary>
public interface IDoorGrain : IGrainWithGuidKey
{
    Task<HandlingResult> ReportAsync(Message<DoorReported> input);

    Task<HandlingResult> FailAsync(Message<DoorReported> input);
}

/// <summary>Keeps what it received for the test and answers with what the body says.</summary>
public sealed class DoorGrain(ReceivedMessages received) : Grain, IDoorGrain
{
    public Task<HandlingResult> ReportAsync(Message<DoorReported> input)
    {
        received.Add(input);
        return Task.FromResult<HandlingResult>(new HandlingResult.AlreadySo(input.Body.Note!));
    }

    public Task<HandlingResult> FailAsync(Message<DoorReported> input) =>
        throw new TransientHandlingException("not ended", new TimeoutException("the socket"));
}

/// <summary>The messages as the grain saw them.</summary>
public sealed class ReceivedMessages
{
    private readonly List<Message<DoorReported>> _messages = [];

    public IReadOnlyList<Message<DoorReported>> All => _messages;

    public void Add(Message<DoorReported> message) => _messages.Add(message);
}
