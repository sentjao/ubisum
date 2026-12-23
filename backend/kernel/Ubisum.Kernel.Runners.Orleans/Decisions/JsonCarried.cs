using System.Text.RegularExpressions;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>
/// Which types a grain call carries as JSON (Kernel spec 2.8 path 2): a message's body and the grain's answer; nothing
/// else, so that any other type of ours fails loudly instead of travelling by chance. Pure.
/// </summary>
internal static partial class JsonCarried
{
    /// <summary>
    /// A message's body: a type of an assembly <c>Ubisum.&lt;Capability&gt;.Contracts</c>. The Kernel is no capability:
    /// its own <c>Contracts</c> package holds no bodies.
    /// </summary>
    public static bool IsContract(Type type) => ContractsAssembly().IsMatch(type.Assembly.GetName().Name ?? "");

    /// <summary>The grain's answer: <see cref="HandlingResult"/> or one of its cases.</summary>
    public static bool IsHandlingResult(Type type) => typeof(HandlingResult).IsAssignableFrom(type);

    [GeneratedRegex(@"\AUbisum\.(?!Kernel\.)[^.]+\.Contracts\z", RegexOptions.CultureInvariant)]
    private static partial Regex ContractsAssembly();
}
