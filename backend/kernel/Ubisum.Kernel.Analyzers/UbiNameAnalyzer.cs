using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Diagnostics;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// UBI0002, a <c>ubi-*</c> name only through <c>UbiHeaders</c> (rule 6, Kernel spec 1.4 item 2). Found by syntax, so
/// an attribute's argument is found too: a string literal starting with <c>ubi-</c> in any case - plain, verbatim,
/// raw, UTF-8 - and an interpolated string whose first text does. Not found, on purpose: a concatenation
/// <c>"ub" + "i-actor"</c>, a deliberate evasion for the review.
/// </summary>
[DiagnosticAnalyzer(LanguageNames.CSharp)]
public sealed class UbiNameAnalyzer : DiagnosticAnalyzer
{
    private const string _prefix = "ubi-";

    public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics { get; } =
        [WireDiagnostics.UbiNameByHand];

    public override void Initialize(AnalysisContext context)
    {
        context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
        context.EnableConcurrentExecution();
        context.RegisterCompilationStartAction(OnCompilationStart);
    }

    private static void OnCompilationStart(CompilationStartAnalysisContext start)
    {
        if (WireHome.Is(start.Compilation))
        {
            return;
        }

        start.RegisterSyntaxNodeAction(
            ReportLiteral, SyntaxKind.StringLiteralExpression, SyntaxKind.Utf8StringLiteralExpression);
        start.RegisterSyntaxNodeAction(ReportInterpolatedString, SyntaxKind.InterpolatedStringExpression);
    }

    /// <summary><c>"…"</c>, <c>@"…"</c>, <c>"""…"""</c> and their UTF-8 forms <c>"…"u8</c>: the literal's value.</summary>
    private static void ReportLiteral(SyntaxNodeAnalysisContext context) =>
        ReportIfUbiName(context, ((LiteralExpressionSyntax)context.Node).Token.ValueText);

    /// <summary><c>$"ubi-{…}"</c>: the text before the first hole.</summary>
    private static void ReportInterpolatedString(SyntaxNodeAnalysisContext context)
    {
        var interpolated = (InterpolatedStringExpressionSyntax)context.Node;
        if (interpolated.Contents.FirstOrDefault() is InterpolatedStringTextSyntax text)
        {
            ReportIfUbiName(context, text.TextToken.ValueText);
        }
    }

    /// <summary>Header and property names compare case-insensitively: <c>"UBI-Actor"</c> is the same header.</summary>
    private static void ReportIfUbiName(SyntaxNodeAnalysisContext context, string text)
    {
        if (text.StartsWith(_prefix, StringComparison.OrdinalIgnoreCase))
        {
            context.ReportDiagnostic(Diagnostic.Create(WireDiagnostics.UbiNameByHand, context.Node.GetLocation(), text));
        }
    }
}
