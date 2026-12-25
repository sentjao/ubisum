using Microsoft.CodeAnalysis;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// The log lines (Kernel spec 8.1 item 2): a line that reaches Azure is a <c>[LoggerMessage]</c> method, so the lines
/// are a catalogue, typed, and within the quota. An error, on by default; every assembly is checked.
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
}
