using System.Text.RegularExpressions;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>
/// Which types a grain call carries as JSON (Kernel spec 2.8 path 2): the bodies, which are the types of the assemblies
/// <c>Ubisum.&lt;Capability&gt;.Contracts</c>, and the runner's answer; nothing else, so that any other type of ours fails
/// loudly instead of travelling by chance. Pure.
/// </summary>
internal static partial class JsonCarried
{
    public static bool Is(Type type)
    {
        ArgumentNullException.ThrowIfNull(type);
        return IsAnswer(type) || ContractsAssembly().IsMatch(type.Assembly.GetName().Name ?? "");
    }

    /// <summary><see cref="HandlingResult"/> or one of its cases.</summary>
    public static bool IsAnswer(Type type) => typeof(HandlingResult).IsAssignableFrom(type);

    [GeneratedRegex(@"\AUbisum\.[^.]+\.Contracts\z", RegexOptions.CultureInvariant)]
    private static partial Regex ContractsAssembly();
}
