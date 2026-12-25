using Microsoft.CodeAnalysis;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// The log lines: a line that reaches Azure is a <c>[LoggerMessage]</c> method, so the lines are a catalogue, typed, and
/// within the quota (Kernel spec 8.1 item 2); a protobuf message is cleaned before the logger sees it (6.10). Errors, on
/// by default; every assembly is checked.
/// </summary>
internal static class LoggingDiagnostics
{
    private const string _category = "Ubisum.Logging";

    public static readonly DiagnosticDescriptor LineNotDeclared = new(
        id: "UBI0005",
        title: "A log line at Information or above only through [LoggerMessage] (8.1)",
        messageFormat: "{0} writes a log line at {1} by hand: declare it as a [LoggerMessage] method",
        category: _category,
        defaultSeverity: DiagnosticSeverity.Error,
        isEnabledByDefault: true,
        description: "A log line at Information, Warning, Error or Critical is a source-generated [LoggerMessage] method (Kernel spec 8.1 item 2): typed fields, one catalogue per capability, no cost when it is off. LogTrace and LogDebug are free - off in Azure (8.3). Log with a level not known at compile time is refused, since its level cannot be proved. A one-off exception is '#pragma warning disable UBI0005' with its reason.");

    public static readonly DiagnosticDescriptor MessageWithoutForLog = new(
        id: "UBI0006",
        title: "A protobuf message in a log only through ForLog(), never turned into a string (6.10)",
        messageFormat: "The text of {0} shows a protobuf message whole, positions included: {1}",
        category: _category,
        defaultSeverity: DiagnosticSeverity.Error,
        isEnabledByDefault: true,
        description: "A protobuf message's ToString() is its full JSON, the fields marked debug_redact included (Kernel spec 6.10). It goes to a log only as message.ForLog(), a RedactedMessage, which is also the type of a [LoggerMessage] method's parameter; its ToString() is the safe text wherever a text for people is needed. A list has no ForLog(): the message that holds it goes to the log. A record, a tuple or an anonymous object writes the messages it holds, so its parts go to the log one by one. A one-off exception is '#pragma warning disable UBI0006' with its reason.");
}
