using System.Collections.Concurrent;
using System.Text.Json;
using Orleans;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>A grain as a relay calls it, one method per form of a link.</summary>
public interface IDoorGrain : IGrainWithGuidKey
{
    Task<HandlingResult> ReportAsync(Message<DoorReported> input);

    Task<DoorReading> LastReadingAsync(Message<DoorReported> input);
}

/// <summary>Answers as the body's note says, and keeps what it received for the test.</summary>
public sealed class DoorGrain(ReceivedMessages received) : Grain, IDoorGrain
{
    public Task<HandlingResult> ReportAsync(Message<DoorReported> input)
    {
        received.Add(this.GetPrimaryKey(), input);
        return Task.FromResult<HandlingResult>(input.Body.Note switch
        {
            "rejected" => new HandlingResult.Rejected("no_device"),
            "key reused" => new HandlingResult.KeyReused("Ubisum.Sample.Contracts.Secret"),
            "transient" => throw new TransientHandlingException("the secret of the database", new TimeoutException()),
            "a bug" => throw new JsonException("the secret of a stored document"),
            _ => new HandlingResult.Done(),
        });
    }

    public Task<DoorReading> LastReadingAsync(Message<DoorReported> input) => Task.FromResult(input.Body.Readings[^1]);
}

/// <summary>What the grains received, by their keys: each test has a device of its own.</summary>
public sealed class ReceivedMessages
{
    private readonly ConcurrentDictionary<Guid, Message<DoorReported>> _byGrain = new();

    public void Add(Guid grainKey, Message<DoorReported> message) => _byGrain[grainKey] = message;

    public Message<DoorReported>? Of(Guid grainKey) => _byGrain.GetValueOrDefault(grainKey);
}
