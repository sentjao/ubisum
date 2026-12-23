using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>The messages as the grain saw them.</summary>
public sealed class ReceivedMessages
{
    private readonly List<Message<DoorReported>> _messages = [];

    public IReadOnlyList<Message<DoorReported>> All => _messages;

    public void Add(Message<DoorReported> message) => _messages.Add(message);
}
