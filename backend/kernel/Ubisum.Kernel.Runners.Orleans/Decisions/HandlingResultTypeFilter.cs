using Orleans.Serialization;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>
/// Lets <see cref="HandlingResult"/> through Orleans' type check (Kernel spec 2.8 path 2). The JSON serializer answers for
/// the concrete cases only, while a grain's answer names its declared, abstract type too: without this a call inside one
/// process passes and a call between two silos fails.
/// </summary>
internal sealed class HandlingResultTypeFilter : ITypeFilter
{
    /// <returns>True for the answer; null, "not mine to say", for any other type.</returns>
    public bool? IsTypeAllowed(Type type) => JsonCarried.IsHandlingResult(type) ? true : null;
}
