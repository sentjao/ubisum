using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>UBI0006's checks, one per way a protobuf message reaches a log or a string (Kernel spec 6.10 item 3).</summary>
internal sealed class ProtoLogChecks(ProtoMessages messages, LogMethods log)
{
    /// <summary>
    /// The parameters of a type's <c>[LoggerMessage]</c> methods. Asked of the type, not of each method: the generator
    /// marks its part of the method <c>[GeneratedCode]</c>, a partial method's attributes are of both parts, and so Roslyn
    /// takes the whole method for generated and does not show it.
    /// </summary>
    public void LogLinesOf(SymbolAnalysisContext context)
    {
        var refused = ((INamedTypeSymbol)context.Symbol)
            .GetMembers()
            .OfType<IMethodSymbol>()
            .Where(log.IsDeclaredLine)
            .SelectMany(m => m.Parameters)
            .Where(p => messages.Is(p.Type));
        foreach (var parameter in refused)
        {
            context.ReportDiagnostic(Refusal(parameter.Type, parameter.Locations[0]));
        }
    }

    /// <summary><c>message.ToString()</c>, <c>string.Format</c> and its like, a log call.</summary>
    public void Call(OperationAnalysisContext context)
    {
        var call = (IInvocationOperation)context.Operation;
        var method = call.TargetMethod;
        if (IsToString(method))
        {
            Report(context, [call.Instance]);
        }
        else if (MakesString(method) || log.IsLogCall(method))
        {
            Report(context, call.Arguments.Select(a => a.Value));
        }
        else if (log.IsDefinition(method))
        {
            ReportTypeArguments(context, method);
        }
    }

    /// <summary><c>message.ToString</c> given as a delegate.</summary>
    public void MethodGroup(OperationAnalysisContext context)
    {
        var reference = (IMethodReferenceOperation)context.Operation;
        if (IsToString(reference.Method))
        {
            Report(context, [reference.Instance]);
        }
    }

    /// <summary><c>"…" + message</c>.</summary>
    public void Concatenation(OperationAnalysisContext context)
    {
        var sum = (IBinaryOperation)context.Operation;
        if (sum.OperatorKind == BinaryOperatorKind.Add && IsString(sum.Type))
        {
            Report(context, [sum.LeftOperand, sum.RightOperand]);
        }
    }

    /// <summary><c>text += message</c>.</summary>
    public void Appending(OperationAnalysisContext context)
    {
        var sum = (ICompoundAssignmentOperation)context.Operation;
        if (sum.OperatorKind == BinaryOperatorKind.Add && IsString(sum.Type))
        {
            Report(context, [sum.Value]);
        }
    }

    /// <summary><c>$"…{message}…"</c>, a string.</summary>
    public void Hole(OperationAnalysisContext context) =>
        Report(context, [((IInterpolationOperation)context.Operation).Expression]);

    /// <summary><c>$"…{message}…"</c> taken by an interpolated string handler, as <c>StringBuilder.Append</c>'s.</summary>
    public void HandlersHole(OperationAnalysisContext context)
    {
        if (((IInterpolatedStringAppendOperation)context.Operation).AppendCall is IInvocationOperation append)
        {
            Report(context, append.Arguments.Select(a => a.Value));
        }
    }

    private static bool IsToString(IMethodSymbol method) =>
        method is { Name: "ToString", IsStatic: false };

    /// <summary>The methods of <c>string</c> that call <c>ToString()</c> on what they are given.</summary>
    private static bool MakesString(IMethodSymbol method) =>
        IsString(method.ContainingType) && method.Name is "Format" or "Concat" or "Join";

    private static bool IsString(ITypeSymbol? type) =>
        type?.SpecialType == SpecialType.System_String;

    private void Report(OperationAnalysisContext context, IEnumerable<IOperation?> values)
    {
        var refused = values.SelectMany(messages.In);
        foreach (var message in refused)
        {
            context.ReportDiagnostic(Refusal(message.Type!, message.Syntax.GetLocation()));
        }
    }

    private void ReportTypeArguments(OperationAnalysisContext context, IMethodSymbol definition)
    {
        var refused = definition.TypeArguments.Where(messages.Is);
        foreach (var type in refused)
        {
            context.ReportDiagnostic(Refusal(type, context.Operation.Syntax.GetLocation()));
        }
    }

    private Diagnostic Refusal(ITypeSymbol type, Location location) =>
        Diagnostic.Create(
            LoggingDiagnostics.MessageWithoutForLog,
            location,
            type.ToDisplayString(SymbolDisplayFormat.CSharpShortErrorMessageFormat),
            RemedyFor(type));

    private string RemedyFor(ITypeSymbol type) =>
        messages.IsOne(type) ? "use message.ForLog()"
        : messages.IsList(type) ? "log the message that holds the list, by its ForLog()"
        : "log its parts one by one, a message by its ForLog()";
}
