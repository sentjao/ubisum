using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0001, JSON only through <c>WireJson</c> (rule 6, Kernel spec 1.4 item 2, 6.4). Found by Roslyn's operations, not
/// by text: <c>new JsonSerializerOptions</c> in every form, a ready instance such as <c>JsonSerializerOptions.Default</c>,
/// and a call that serializes with settings other than given options. ASP.NET Core's own JSON methods without options
/// are not refused: they take the app's, which the host sets by <c>WireJson.Apply</c> (6.4).
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class JsonAnalyzer : DiagnosticAnalyzer
{
    private const string _aspNetCore = "Microsoft.AspNetCore.";

    public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics { get; } =
        [WireDiagnostics.JsonNotThroughWireJson];

    public override void Initialize(AnalysisContext context)
    {
        context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
        context.EnableConcurrentExecution();
        context.RegisterCompilationStartAction(OnCompilationStart);
    }

    private static void OnCompilationStart(CompilationStartAnalysisContext start)
    {
        if (WireHome.Is(start.Compilation) || JsonTypes.Find(start.Compilation) is not { } json)
        {
            return;
        }

        start.RegisterOperationAction(c => ReportNewOptions(c, json), OperationKind.ObjectCreation);
        start.RegisterOperationAction(c => ReportReadyOptions(c, json), OperationKind.PropertyReference);
        start.RegisterOperationAction(c => ReportOwnSettings(c, json), OperationKind.Invocation);
    }

    /// <summary><c>new JsonSerializerOptions()</c>, a target-typed <c>new()</c> and the copy <c>new JsonSerializerOptions(other)</c> alike.</summary>
    private static void ReportNewOptions(OperationAnalysisContext context, JsonTypes json)
    {
        if (json.IsOptions(context.Operation.Type))
        {
            Report(context, "new JsonSerializerOptions");
        }
    }

    /// <summary><c>JsonSerializerOptions.Default</c>, <c>.Web</c>, <c>.Strict</c> and any later ready instance.</summary>
    private static void ReportReadyOptions(OperationAnalysisContext context, JsonTypes json)
    {
        var property = ((IPropertyReferenceOperation)context.Operation).Property;
        if (property.IsStatic && json.IsOptions(property.ContainingType) && json.IsOptions(property.Type))
        {
            Report(context, $"JsonSerializerOptions.{property.Name}");
        }
    }

    private static void ReportOwnSettings(OperationAnalysisContext context, JsonTypes json)
    {
        var call = (IInvocationOperation)context.Operation;
        if (TakesOwnSettings(call, json))
        {
            Report(context, $"{call.TargetMethod.ContainingType.Name}.{call.TargetMethod.Name} without options");
        }
    }

    /// <summary>
    /// Any library's method whose options are left out or <c>null</c> (ASP.NET Core's excepted), or that takes a
    /// <c>JsonTypeInfo</c> or a context; and every overload without options of <c>JsonSerializer</c> and
    /// <c>System.Net.Http.Json</c>.
    /// </summary>
    private static bool TakesOwnSettings(IInvocationOperation call, JsonTypes json)
    {
        var method = call.TargetMethod;
        return method.Parameters.Any(p => json.IsOptions(p.Type))
            ? !call.Arguments.Any(a => GivesOptions(a, json)) && !IsAspNetCore(method)
            : method.Parameters.Any(p => json.CarriesSettings(p.Type)) || json.Defaults(method.ContainingType);
    }

    private static bool GivesOptions(IArgumentOperation argument, JsonTypes json) =>
        json.IsOptions(argument.Parameter?.Type)
        && argument.ArgumentKind == ArgumentKind.Explicit
        && argument.Value.ConstantValue is not { HasValue: true, Value: null };

    private static bool IsAspNetCore(IMethodSymbol method) =>
        $"{method.ContainingNamespace.ToDisplayString()}.".StartsWith(_aspNetCore, StringComparison.Ordinal);

    private static void Report(OperationAnalysisContext context, string found) =>
        context.ReportDiagnostic(
            Diagnostic.Create(WireDiagnostics.JsonNotThroughWireJson, context.Operation.Syntax.GetLocation(), found));
}
