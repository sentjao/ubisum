using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0003, a GUID's bytes only through <c>GuidBytesExtensions</c> (rule 6, Kernel spec 1.4 item 2, 2.9). Every
/// <see cref="Guid"/> method and constructor between a GUID and its 16 bytes, with <c>bigEndian</c> or without: one way
/// to write it, no argument to evaluate. Not found, on purpose: <c>MemoryMarshal</c> or <c>Unsafe</c> over a GUID.
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class GuidBytesAnalyzer : DiagnosticAnalyzer
{
    public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics { get; } =
        [WireDiagnostics.GuidBytesNotThroughWire];

    public override void Initialize(AnalysisContext context)
    {
        context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
        context.EnableConcurrentExecution();
        context.RegisterCompilationStartAction(OnCompilationStart);
    }

    private static void OnCompilationStart(CompilationStartAnalysisContext start)
    {
        var guid = start.Compilation.GetTypeByMetadataName("System.Guid");
        if (WireHome.Is(start.Compilation) || guid is null)
        {
            return;
        }

        start.RegisterOperationAction(
            c => ReportToBytes(c, guid), OperationKind.Invocation, OperationKind.MethodReference);
        start.RegisterOperationAction(c => ReportFromBytes(c, guid), OperationKind.ObjectCreation);
    }

    /// <summary><c>ToByteArray()</c>, <c>ToByteArray(bool)</c>, <c>TryWriteBytes(Span&lt;byte&gt;)</c>, <c>TryWriteBytes(Span&lt;byte&gt;, bool, out int)</c>.</summary>
    private static void ReportToBytes(OperationAnalysisContext context, INamedTypeSymbol guid)
    {
        var method = MethodOperations.MethodOf(context.Operation);
        if (Same(method.ContainingType, guid) && method.Name is "ToByteArray" or "TryWriteBytes")
        {
            Report(context, $"Guid.{method.Name}{Parameters(method)}");
        }
    }

    /// <summary><c>new Guid(byte[])</c>, <c>new Guid(ReadOnlySpan&lt;byte&gt;)</c>, <c>new Guid(ReadOnlySpan&lt;byte&gt;, bool)</c>: the 16 bytes as one block.</summary>
    private static void ReportFromBytes(OperationAnalysisContext context, INamedTypeSymbol guid)
    {
        var constructor = ((IObjectCreationOperation)context.Operation).Constructor;
        if (constructor is not null && Same(constructor.ContainingType, guid) && TakesBytesFirst(constructor))
        {
            Report(context, $"new Guid{Parameters(constructor)}");
        }
    }

    private static bool TakesBytesFirst(IMethodSymbol constructor) =>
        constructor.Parameters.FirstOrDefault()?.Type.ToDisplayString() is "byte[]" or "System.ReadOnlySpan<byte>";

    private static string Parameters(IMethodSymbol method) =>
        $"({string.Join(", ", method.Parameters.Select(p => p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)))})";

    private static bool Same(ITypeSymbol? type, INamedTypeSymbol expected) =>
        SymbolEqualityComparer.Default.Equals(type, expected);

    private static void Report(OperationAnalysisContext context, string found) =>
        context.ReportDiagnostic(
            Diagnostic.Create(WireDiagnostics.GuidBytesNotThroughWire, context.Operation.Syntax.GetLocation(), found));
}
