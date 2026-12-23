using Orleans;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>A grain as a relay calls it: one message in, the runner's answer out.</summary>
public interface IDoorGrain : IGrainWithGuidKey
{
    Task<HandlingResult> AnswerWithNoteAsync(Message<DoorReported> input);

    Task<HandlingResult> ThrowTransientAsync(Message<DoorReported> input);
}

/// <summary>Keeps what it received for the test; answers with the body's note, or fails as a runner does.</summary>
public sealed class DoorGrain(ReceivedMessages received) : Grain, IDoorGrain
{
    public Task<HandlingResult> AnswerWithNoteAsync(Message<DoorReported> input)
    {
        received.Add(input);
        return Task.FromResult<HandlingResult>(new HandlingResult.AlreadySo(input.Body.Note!));
    }

    public Task<HandlingResult> ThrowTransientAsync(Message<DoorReported> input) =>
        throw new TransientHandlingException("not ended", new TimeoutException("the connection to the database timed out"));
}
