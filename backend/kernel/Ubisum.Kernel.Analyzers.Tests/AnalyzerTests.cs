using Microsoft.CodeAnalysis.CSharp.Testing;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Testing;

namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// One analyzer's tests: a piece of code compiled against .NET 10's reference assemblies, <c>Ubisum.Kernel.Wire</c> and
/// the libraries the rules are about, in an assembly of the given name, and the diagnostics it must give -
/// marked in the code as <c>{|#0:…|}</c>, the location of argument 0.
/// </summary>
public abstract class AnalyzerTests<TAnalyzer>
    where TAnalyzer : DiagnosticAnalyzer, new()
{
    /// <summary>An assembly outside the Kernel, as a host's.</summary>
    protected const string HostAssembly = "Ubisum.SomeHost";

    /// <summary>The diagnostic of the analyzer's one descriptor at <c>{|#location:…|}</c>, with its message's arguments.</summary>
    protected static DiagnosticResult Error(int location, params object[] arguments) =>
        new DiagnosticResult(new TAnalyzer().SupportedDiagnostics.Single()).WithLocation(location).WithArguments(arguments);

    protected static Task Verify(string code, params DiagnosticResult[] expected) =>
        VerifyIn(HostAssembly, code, expected);

    protected static Task VerifyIn(string assembly, string code, params DiagnosticResult[] expected) =>
        Verify(TestOf(assembly, code), expected);

    /// <summary>The code beside a source generator's file, which no analyzer of ours checks.</summary>
    protected static Task VerifyBesideGenerated(string generated, string code, params DiagnosticResult[] expected)
    {
        var test = TestOf(HostAssembly, code);
        test.TestState.Sources.Add(("Generated.g.cs", generated));
        return Verify(test, expected);
    }

    private static Task Verify(CSharpAnalyzerTest<TAnalyzer, DefaultVerifier> test, DiagnosticResult[] expected)
    {
        test.ExpectedDiagnostics.AddRange(expected);
        return test.RunAsync(TestContext.Current.CancellationToken);
    }

    private static CSharpAnalyzerTest<TAnalyzer, DefaultVerifier> TestOf(string assembly, string code)
    {
        var test = new CSharpAnalyzerTest<TAnalyzer, DefaultVerifier>
        {
            TestCode = code,
            ReferenceAssemblies = ReferenceAssemblies.Net.Net100,
        };
        test.TestState.AdditionalReferences.Add(typeof(Wire.MessageId).Assembly);
        test.TestState.AdditionalReferences.Add(typeof(Microsoft.Extensions.Logging.ILogger).Assembly);
        test.TestState.AdditionalReferences.Add(typeof(Google.Protobuf.IMessage).Assembly);
        test.TestState.AdditionalReferences.Add(typeof(CompiledRecord).Assembly);
        test.SolutionTransforms.Add((solution, project) => solution.WithProjectAssemblyName(project, assembly));
        return test;
    }
}
