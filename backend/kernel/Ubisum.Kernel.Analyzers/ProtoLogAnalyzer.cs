using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0006, a protobuf message goes to a log only as <c>message.ForLog()</c>, and is never turned into a string by hand
/// (Kernel spec 6.10 item 3; the author, 25.12): its <c>ToString()</c> is the full JSON, positions included. Refused,
/// for a message, a list of them, and a record, a tuple or an anonymous object that holds one: a parameter of a
/// <c>[LoggerMessage]</c> method, an argument of a log call, interpolation, <c>"…" + message</c>, <c>string.Format</c>
/// and its like, <c>ToString()</c>. Not found: a message in a variable of type <c>object</c>. The generated code is not
/// checked.
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class ProtoLogAnalyzer : DiagnosticAnalyzer
{
    public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics { get; } =
        [LoggingDiagnostics.MessageWithoutForLog];

    public override void Initialize(AnalysisContext context)
    {
        context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
        context.EnableConcurrentExecution();
        context.RegisterCompilationStartAction(OnCompilationStart);
    }

    private static void OnCompilationStart(CompilationStartAnalysisContext start)
    {
        var message = start.Compilation.GetTypeByMetadataName("Google.Protobuf.IMessage");
        if (message is null)
        {
            return;
        }

        var checks = new ProtoLogChecks(new ProtoMessages(message), new LogMethods(start.Compilation));
        start.RegisterSymbolAction(checks.LogLinesOf, SymbolKind.NamedType);
        start.RegisterOperationAction(checks.Call, OperationKind.Invocation);
        start.RegisterOperationAction(checks.MethodGroup, OperationKind.MethodReference);
        start.RegisterOperationAction(checks.Concatenation, OperationKind.Binary);
        start.RegisterOperationAction(checks.Appending, OperationKind.CompoundAssignment);
        start.RegisterOperationAction(checks.Hole, OperationKind.Interpolation);
        start.RegisterOperationAction(checks.HandlersHole, OperationKind.InterpolatedStringAppendFormatted);
    }
}
