using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

namespace Ubisum.Kernel.Testing.Tests;

/// <summary>
/// A small host compiled from the test's own text, for the rules read DLLs from the disk. It is three assemblies, the host
/// referencing the third only through the second: <c>Host</c> → <c>Service</c> → <c>Far</c>.
/// </summary>
internal static class SampleHost
{
    private const string _usings =
        """
        global using System;
        global using System.Threading.Tasks;
        global using Microsoft.AspNetCore.Builder;
        global using Microsoft.Extensions.DependencyInjection;
        global using Orleans;
        global using Ubisum.Kernel.Relays;
        global using Ubisum.Kernel.Runners.Orleans;
        global using Ubisum.Kernel.Storage;
        """;

    private static readonly string _folder =
        Directory.CreateDirectory(Path.Combine(AppContext.BaseDirectory, "samples")).FullName;

    /// <summary>What the samples may reference: all that the tests themselves run with, the real Relays included.</summary>
    private static readonly MetadataReference[] _platform =
        [.. ((string)AppContext.GetData("TRUSTED_PLATFORM_ASSEMBLIES")!)
            .Split(Path.PathSeparator)
            .Select(path => MetadataReference.CreateFromFile(path))];

    private static int _count;

    /// <summary>Compiles and loads the host.</summary>
    /// <param name="program">Its <c>Program.cs</c>, of top-level statements.</param>
    /// <param name="service">The types of the service it references.</param>
    /// <param name="far">The types of the assembly that only the service references.</param>
    public static Assembly Compile(string program, string service = "", string far = "")
    {
        var name = $"Ubisum.Sample{Interlocked.Increment(ref _count)}";
        var farPath = Emit($"{name}.Far", $"public class Far; {far}", OutputKind.DynamicallyLinkedLibrary);
        var servicePath = Emit(
            $"{name}.Service", $"public class Service : Far; {service}", OutputKind.DynamicallyLinkedLibrary, farPath);
        var hostPath = Emit($"{name}.Host", $"_ = new Service(); {program}", OutputKind.ConsoleApplication, farPath, servicePath);

        Assembly.LoadFrom(farPath);
        Assembly.LoadFrom(servicePath);
        return Assembly.LoadFrom(hostPath);
    }

    private static string Emit(string name, string code, OutputKind kind, params string[] references)
    {
        var path = Path.Combine(_folder, $"{name}.dll");
        var result = CSharpCompilation.Create(
                name,
                [CSharpSyntaxTree.ParseText(_usings), CSharpSyntaxTree.ParseText(code)],
                [.. _platform, .. references.Select(reference => MetadataReference.CreateFromFile(reference))],
                new CSharpCompilationOptions(kind))
            .Emit(path);
        Assert.True(result.Success, string.Join('\n', result.Diagnostics));
        return path;
    }
}
