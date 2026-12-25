using System.Diagnostics.CodeAnalysis;
using Google.Protobuf;

namespace Ubisum.Kernel.Protobuf;

/// <summary>A protobuf message in a log line (Kernel spec 6.10).</summary>
public static class ProtoLogExtensions
{
    /// <summary>
    /// The message as a log may show it, given to a <c>[LoggerMessage]</c> method in the message's place:
    /// <c>log.RejectedWarn(deviceId, position.ForLog())</c>. A list has none of its own: the message that holds the
    /// list goes to the log.
    /// </summary>
    /// <returns>Null for a message that is not set, so that a log line never fails the work around it.</returns>
    [return: NotNullIfNotNull(nameof(message))]
    public static RedactedMessage? ForLog(this IMessage? message) =>
        message is null ? null : new RedactedMessage(message);
}
