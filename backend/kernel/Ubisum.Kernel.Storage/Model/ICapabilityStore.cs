using Marten;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The base of a capability's store marker (Kernel spec 5.6, item 1). Each capability declares its own marker in its
/// <c>.Infrastructure</c> project, with its name:
/// <code>
/// public interface IIncidentStore : ICapabilityStore
/// {
///     static string ICapabilityStore.Capability => "incident";
/// }
/// </code>
/// Marten registers a separate store only through an interface of its own (<c>AddMartenStore&lt;T&gt;()</c> generates a
/// class for it), and DI tells the stores apart by it. Not generic (the author, 19.12): the marker itself declares whose
/// it is, so the registration takes no name, and a marker without a name does not compile (CS8920).
/// </summary>
public interface ICapabilityStore : IDocumentStore
{
    /// <summary>The capability's name as in its IDs (Kernel spec 2.5): <c>incident</c>, <c>device-telemetry</c>.</summary>
    static abstract string Capability { get; }
}
