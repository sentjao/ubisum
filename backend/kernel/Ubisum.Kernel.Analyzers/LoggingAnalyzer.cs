using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0005, a log line at <c>Information</c> or above only through <c>[LoggerMessage]</c> (Kernel spec 8.1 item 2; the
/// author, 14.12). Refused: <c>LogInformation</c>, <c>LogWarning</c>, <c>LogError</c>, <c>LogCritical</c>, and
/// <c>Log</c> - the extension or <c>ILogger</c>'s own - whose level is a constant of <c>Information</c> or above or is
/// not known at compile time. <c>LogTrace</c> and <c>LogDebug</c> pass. The generated code is not checked.
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class LoggingAnalyzer : DiagnosticAnalyzer
{
    private const int _information = 2;   // Microsoft.Extensions.Logging.LogLevel
    private const int _none = 6;
    private const string _levelParameter = "logLevel";
    private const string _unknownLevel = "a level not known at compile time";

    private static readonly ImmutableDictionary<string, string> _refusedByName = new Dictionary<string, string>
    {
        ["LogInformation"] = "Information",
        ["LogWarning"] = "Warning",
        ["LogError"] = "Error",
        ["LogCritical"] = "Critical",
    }.ToImmutableDictionary();

    private static readonly string[] _levels = ["Trace", "Debug", "Information", "Warning", "Error", "Critical", "None"];

    public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics { get; } =
        [LoggingDiagnostics.LineNotDeclared];

    public override void Initialize(AnalysisContext context)
    {
        context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
        context.EnableConcurrentExecution();
        context.RegisterCompilationStartAction(OnCompilationStart);
    }

    private static void OnCompilationStart(CompilationStartAnalysisContext start)
    {
        var extensions = start.Compilation.GetTypeByMetadataName("Microsoft.Extensions.Logging.LoggerExtensions");
        var logger = start.Compilation.GetTypeByMetadataName("Microsoft.Extensions.Logging.ILogger");
        if (extensions is null || logger is null)
        {
            return;
        }

        start.RegisterOperationAction(
            c => Check(c, extensions, logger), OperationKind.Invocation, OperationKind.MethodReference);
    }

    private static void Check(OperationAnalysisContext context, INamedTypeSymbol extensions, INamedTypeSymbol logger)
    {
        var method = MethodOperations.MethodOf(context.Operation);
        var level = RefusedLevel(context.Operation, method, extensions, logger);
        if (level is not null)
        {
            context.ReportDiagnostic(Diagnostic.Create(
                LoggingDiagnostics.LineNotDeclared, context.Operation.Syntax.GetLocation(), method.Name, level));
        }
    }

    /// <summary>The level a refused call writes at, as the message shows it; <c>null</c> when the call passes.</summary>
    private static string? RefusedLevel(
        IOperation operation, IMethodSymbol method, INamedTypeSymbol extensions, INamedTypeSymbol logger)
    {
        if (SymbolEqualityComparer.Default.Equals(method.ContainingType, extensions))
        {
            return _refusedByName.TryGetValue(method.Name, out var named) ? named
                : method.Name == "Log" ? RefusedLevelOf(operation)
                : null;
        }

        return method.Name == "Log" && IsLoggersLog(method, logger) ? RefusedLevelOf(operation) : null;
    }

    /// <summary><c>ILogger.Log</c>, called on the interface or on a type that implements it.</summary>
    private static bool IsLoggersLog(IMethodSymbol method, INamedTypeSymbol logger)
    {
        var definition = method.OriginalDefinition;
        if (SymbolEqualityComparer.Default.Equals(definition.ContainingType, logger))
        {
            return true;
        }

        var implemented = logger.GetMembers("Log").FirstOrDefault();
        return implemented is not null
            && definition.ContainingType.AllInterfaces.Contains(logger, SymbolEqualityComparer.Default)
            && SymbolEqualityComparer.Default.Equals(
                definition.ContainingType.FindImplementationForInterfaceMember(implemented), definition);
    }

    /// <summary>The <c>logLevel</c> argument: refused at <c>Information</c> and above, or when it is not a constant.</summary>
    private static string? RefusedLevelOf(IOperation operation)
    {
        if (operation is not IInvocationOperation invocation)
        {
            return _unknownLevel;   // a method group: the level comes later
        }

        var argument = invocation.Arguments.FirstOrDefault(a => a.Parameter?.Name == _levelParameter);
        var constant = argument?.Value.ConstantValue;
        if (constant is not { HasValue: true, Value: int level })
        {
            return _unknownLevel;
        }

        return level is >= _information and < _none ? _levels[level] : null;
    }
}
