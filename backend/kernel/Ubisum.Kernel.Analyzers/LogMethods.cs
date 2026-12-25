using Microsoft.CodeAnalysis;

namespace Ubisum.Kernel.Analyzers;

/// <summary>The methods of <c>Microsoft.Extensions.Logging</c> that write a log line or declare one.</summary>
internal sealed class LogMethods(Compilation compilation)
{
    private readonly INamedTypeSymbol? _logger = Find(compilation, "ILogger");
    private readonly INamedTypeSymbol? _extensions = Find(compilation, "LoggerExtensions");
    private readonly INamedTypeSymbol? _loggerMessage = Find(compilation, "LoggerMessage");
    private readonly INamedTypeSymbol? _attribute = Find(compilation, "LoggerMessageAttribute");

    /// <summary>A log line declared as a <c>[LoggerMessage]</c> method.</summary>
    public bool IsDeclaredLine(IMethodSymbol method) =>
        method.GetAttributes().Any(a => Same(a.AttributeClass, _attribute));

    /// <summary>
    /// <c>log.LogDebug(…)</c>, <c>log.Log(…)</c>, <c>log.BeginScope(…)</c>, on <c>ILogger</c> or on a type that
    /// implements it, and a call of a declared line.
    /// </summary>
    public bool IsLogCall(IMethodSymbol method) =>
        Same(method.ContainingType, _extensions) || IsLogger(method.ContainingType) || IsDeclaredLine(method);

    /// <summary><c>LoggerMessage.Define&lt;T&gt;(…)</c>: a line declared by hand, its values' types as type arguments.</summary>
    public bool IsDefinition(IMethodSymbol method) =>
        Same(method.ContainingType, _loggerMessage);

    private bool IsLogger(INamedTypeSymbol? type) =>
        Same(type, _logger) || type?.AllInterfaces.Any(i => Same(i, _logger)) == true;

    private static bool Same(INamedTypeSymbol? type, INamedTypeSymbol? expected) =>
        expected is not null && SymbolEqualityComparer.Default.Equals(type, expected);

    private static INamedTypeSymbol? Find(Compilation compilation, string name) =>
        compilation.GetTypeByMetadataName($"Microsoft.Extensions.Logging.{name}");
}
