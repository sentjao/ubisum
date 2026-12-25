using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0004, <c>MessageId.FromStorage</c> only in the Kernel (rule 6, Kernel spec 1.4 item 2, 2.4): the one way from a
/// GUID to an <c>Id</c>, for an <c>Id</c> the Kernel itself stored. The Kernel's own assemblies, <c>Ubisum.Kernel.*</c>,
/// are not checked; everywhere else an <c>Id</c> is computed by <c>Ids</c> or parsed by <c>MessageId.TryParse</c>.
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class FromStorageAnalyzer : DiagnosticAnalyzer
{
    private const string _kernelAssemblies = "Ubisum.Kernel.";

    public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics { get; } =
        [WireDiagnostics.FromStorageOutsideKernel];

    public override void Initialize(AnalysisContext context)
    {
        context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
        context.EnableConcurrentExecution();
        context.RegisterCompilationStartAction(OnCompilationStart);
    }

    private static void OnCompilationStart(CompilationStartAnalysisContext start)
    {
        var messageId = start.Compilation.GetTypeByMetadataName("Ubisum.Kernel.Wire.MessageId");
        if (IsKernel(start.Compilation) || messageId is null)
        {
            return;
        }

        start.RegisterOperationAction(
            c => ReportFromStorage(c, messageId), OperationKind.Invocation, OperationKind.MethodReference);
    }

    private static bool IsKernel(Compilation compilation) =>
        compilation.AssemblyName?.StartsWith(_kernelAssemblies, StringComparison.Ordinal) == true;

    /// <summary>A call <c>MessageId.FromStorage(g)</c>, or the method group in <c>guids.Select(MessageId.FromStorage)</c>.</summary>
    private static void ReportFromStorage(OperationAnalysisContext context, INamedTypeSymbol messageId)
    {
        var method = MethodOperations.MethodOf(context.Operation);
        if (SymbolEqualityComparer.Default.Equals(method.ContainingType, messageId) && method.Name == "FromStorage")
        {
            context.ReportDiagnostic(
                Diagnostic.Create(WireDiagnostics.FromStorageOutsideKernel, context.Operation.Syntax.GetLocation()));
        }
    }}
