using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0001, JSON only through <c>WireJson</c> (rule 6, Kernel spec 1.4 item 2). Found by Roslyn's operations, not by
/// text: <c>new JsonSerializerOptions</c> in every form, a ready instance such as <c>JsonSerializerOptions.Default</c>,
/// and a call whose options are not given - <c>JsonSerializer</c>'s take <c>Default</c>, <c>System.Net.Http.Json</c>'s
/// <c>Web</c> (6.4). ASP.NET Core's own JSON methods are not refused: without options they take the app's, which the
/// host sets by <c>WireJson.Apply</c> (6.4).
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class JsonAnalyzer : DiagnosticAnalyzer
{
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
        var options = start.Compilation.GetTypeByMetadataName("System.Text.Json.JsonSerializerOptions");
        if (WireHome.Is(start.Compilation) || options is null)
        {
            return;
        }

        var defaulting = TypesDefaultingOptions(start.Compilation);
        start.RegisterOperationAction(c => ReportNewOptions(c, options), OperationKind.ObjectCreation);
        start.RegisterOperationAction(c => ReportReadyOptions(c, options), OperationKind.PropertyReference);
        start.RegisterOperationAction(c => ReportCallWithoutOptions(c, defaulting, options), OperationKind.Invocation);
    }

    /// <summary>The types whose methods take settings of their own when the options are left out.</summary>
    private static ImmutableArray<INamedTypeSymbol> TypesDefaultingOptions(Compilation compilation) =>
    [
        .. new[]
            {
                "System.Text.Json.JsonSerializer",
                "System.Net.Http.Json.HttpClientJsonExtensions",
                "System.Net.Http.Json.HttpContentJsonExtensions",
                "System.Net.Http.Json.JsonContent",
            }
            .Select(compilation.GetTypeByMetadataName)
            .OfType<INamedTypeSymbol>(),
    ];

    /// <summary><c>new JsonSerializerOptions()</c>, a target-typed <c>new()</c> and the copy <c>new JsonSerializerOptions(other)</c> alike.</summary>
    private static void ReportNewOptions(OperationAnalysisContext context, INamedTypeSymbol options)
    {
        if (Same(context.Operation.Type, options))
        {
            Report(context, "new JsonSerializerOptions");
        }
    }

    /// <summary><c>JsonSerializerOptions.Default</c>, <c>.Web</c>, <c>.Strict</c> and any later ready instance.</summary>
    private static void ReportReadyOptions(OperationAnalysisContext context, INamedTypeSymbol options)
    {
        var property = ((IPropertyReferenceOperation)context.Operation).Property;
        if (property.IsStatic && Same(property.ContainingType, options) && Same(property.Type, options))
        {
            Report(context, $"JsonSerializerOptions.{property.Name}");
        }
    }

    /// <summary><c>JsonSerializer.Serialize(value)</c>, <c>client.PostAsJsonAsync(uri, value)</c>: options left out or <c>null</c>.</summary>
    private static void ReportCallWithoutOptions(
        OperationAnalysisContext context, ImmutableArray<INamedTypeSymbol> defaulting, INamedTypeSymbol options)
    {
        var call = (IInvocationOperation)context.Operation;
        var type = call.TargetMethod.ContainingType;
        if (defaulting.Any(d => Same(type, d)) && !call.Arguments.Any(a => GivesOptions(a, options)))
        {
            Report(context, $"{type.Name}.{call.TargetMethod.Name} without options");
        }
    }

    private static bool GivesOptions(IArgumentOperation argument, INamedTypeSymbol options) =>
        Same(argument.Parameter?.Type, options)
        && argument.ArgumentKind == ArgumentKind.Explicit
        && argument.Value.ConstantValue is not { HasValue: true, Value: null };

    private static bool Same(ITypeSymbol? type, INamedTypeSymbol expected) =>
        SymbolEqualityComparer.Default.Equals(type, expected);

    private static void Report(OperationAnalysisContext context, string found) =>
        context.ReportDiagnostic(
            Diagnostic.Create(WireDiagnostics.JsonNotThroughWireJson, context.Operation.Syntax.GetLocation(), found));
}
