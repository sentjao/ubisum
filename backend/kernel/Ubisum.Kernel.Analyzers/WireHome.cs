using Microsoft.CodeAnalysis;

namespace Ubisum.Kernel.Analyzers;

/// <summary>The wire's home, <c>Ubisum.Kernel.Wire</c>: rule 6 does not check it (Kernel spec 1.4 item 2).</summary>
internal static class WireHome
{
    private const string _assemblyName = "Ubisum.Kernel.Wire";

    public static bool Is(Compilation compilation) => compilation.AssemblyName == _assemblyName;
}
