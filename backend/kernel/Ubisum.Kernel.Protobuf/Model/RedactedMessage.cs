using Google.Protobuf;

namespace Ubisum.Kernel.Protobuf;

/// <summary>
/// A protobuf message for people: a log line, a support task, the quarantine's readable form (Kernel spec 6.10). Its
/// text is the message's JSON with <c>"****"</c> in place of every value marked <c>debug_redact</c> in the .proto.
/// Made by <see cref="ProtoLogExtensions.ForLog"/>.
/// </summary>
public sealed class RedactedMessage
{
    private readonly Lazy<string> _json;

    internal RedactedMessage(IMessage message)
    {
        _json = new Lazy<string>(() => SafeJson.Of(message));
    }

    /// <summary>The safe JSON, made once, when first asked: a line that is not written costs nothing.</summary>
    public override string ToString() =>
        _json.Value;
}
