using Orleans;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>
/// <see cref="Message{T}"/> to its surrogate and back (Kernel spec 2.8 path 2); pure. Orleans finds it by the attribute
/// and calls it for a call inside one process too, where the argument is copied.
/// </summary>
/// <typeparam name="T">The contract type of the body.</typeparam>
[RegisterConverter]
public sealed class MessageConverter<T> : IConverter<Message<T>, MessageSurrogate<T>>
{
    public Message<T> ConvertFromSurrogate(in MessageSurrogate<T> surrogate) =>
        new(
            MessageId.FromStorage(surrogate.Id),
            MessageId.FromStorage(surrogate.CorrelationId),
            MessageId.FromStorage(surrogate.CausationId),
            surrogate.ReceivedAt,
            ActorOf(surrogate.Actor),
            surrogate.Body)
        {
            ParkedParts = surrogate.ParkedParts ?? [],
            RequestHash = surrogate.RequestHash,
        };

    public MessageSurrogate<T> ConvertToSurrogate(in Message<T> value) =>
        new()
        {
            Id = value.Id.Value,
            CorrelationId = value.CorrelationId.Value,
            CausationId = value.CausationId.Value,
            ReceivedAt = value.ReceivedAt,
            Actor = UbiHeaderFormat.FormatActor(value.Actor),
            Body = value.Body,
            ParkedParts = [.. value.ParkedParts],
            RequestHash = value.RequestHash,
        };

    private static Actor ActorOf(string value) =>
        UbiHeaderFormat.TryParseActor(value, out var actor)
            ? actor
            : throw new FormatException($"'{value}' is not an actor of Kernel spec 2.3.");
}
