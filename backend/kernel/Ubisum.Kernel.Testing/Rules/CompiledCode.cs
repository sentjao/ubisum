using System.Buffers.Binary;
using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
using System.Reflection.PortableExecutable;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// What a compiled assembly says of itself, read from its DLL by .NET's own <c>System.Reflection.Metadata</c>: the two
/// questions that ArchUnitNET 0.13.5 does not answer for a <c>Program.cs</c> of top-level statements.
/// </summary>
internal static class CompiledCode
{
    /// <summary>The IL instruction <c>call</c>; the four bytes after it are the called method's token.</summary>
    private const byte _call = 0x28;

    /// <summary>Whether the assembly's code uses the type: the compiler lists every foreign type it uses in one table.</summary>
    public static bool Mentions(Assembly assembly, string typeNamespace, string typeName)
    {
        using var file = new PEReader(File.OpenRead(assembly.Location));
        var code = file.GetMetadataReader();
        return code.TypeReferences
            .Select(code.GetTypeReference)
            .Any(type => code.StringComparer.Equals(type.Namespace, typeNamespace)
                && code.StringComparer.Equals(type.Name, typeName));
    }

    /// <summary>How many times the assembly's own methods, lambdas included, call a foreign static method of this name.</summary>
    public static int CallsIn(Assembly assembly, string method)
    {
        using var file = new PEReader(File.OpenRead(assembly.Location));
        var code = file.GetMetadataReader();
        var tokens = TokensOf(code, method);
        return code.MethodDefinitions
            .Select(handle => code.GetMethodDefinition(handle).RelativeVirtualAddress)
            .Where(address => address != 0) // an abstract method has no body
            .Sum(address => CallsIn(file.GetMethodBody(address).GetILBytes()!, tokens));
    }

    /// <summary>The numbers by which this assembly's instructions name the foreign method.</summary>
    private static HashSet<int> TokensOf(MetadataReader code, string method) =>
        code.MemberReferences
            .Where(handle => code.StringComparer.Equals(code.GetMemberReference(handle).Name, method))
            .Select(handle => MetadataTokens.GetToken(handle))
            .ToHashSet();

    private static int CallsIn(byte[] body, HashSet<int> tokens) =>
        Enumerable.Range(0, Math.Max(0, body.Length - sizeof(int)))
            .Count(at => body[at] == _call
                && tokens.Contains(BinaryPrimitives.ReadInt32LittleEndian(body.AsSpan(at + 1))));
}
