using Microsoft.CodeAnalysis.CSharp.Testing;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Testing;

namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// One analyzer's tests: a piece of code compiled against .NET 10's reference assemblies and <c>Ubisum.Kernel.Wire</c>,
/// in an assembly of the given name, and the diagnostics it must give - marked in the code as <c>{|#0:…|}</c>, the location of argument 0.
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

    protected static Task VerifyIn(string assembly, string code, params DiagnosticResult[] expected)
    {
        var test = new CSharpAnalyzerTest<TAnalyzer, DefaultVerifier>
        {
            TestCode = code,
            ReferenceAssemblies = ReferenceAssemblies.Net.Net100,
        };
        test.TestState.AdditionalReferences.Add(typeof(Wire.MessageId).Assembly);
        test.TestState.AdditionalReferences.Add(typeof(Microsoft.Extensions.Logging.ILogger).Assembly);
        test.SolutionTransforms.Add((solution, project) => solution.WithProjectAssemblyName(project, assembly));
        test.ExpectedDiagnostics.AddRange(expected);
        return test.RunAsync(TestContext.Current.CancellationToken);
    }
}
