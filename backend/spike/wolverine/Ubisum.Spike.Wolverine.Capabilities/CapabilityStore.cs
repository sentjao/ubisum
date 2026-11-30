using Marten;

namespace Ubisum.Spike.Wolverine.Capabilities;

/// <summary>
/// The Kernel's marker type of a capability's own Marten store (Kernel spec chapter 5, point 4, rule (1): Marten's
/// separate store, <c>AddMartenStore&lt;T&gt;()</c>, the marker type the Kernel's) - one generic marker, closed per
/// capability, so that the Kernel would register a store from <c>AddCapability&lt;…&gt;()</c> with no type written by
/// the capability. Shown not to work on Marten 9.58.0 for a second capability (<c>CapabilityScenarios</c>): Marten
/// emits a class per marker named after the marker's <c>Type.Name</c> - <c>ICapabilityStore`1</c> for every
/// capability - and the second one fails "Duplicate type name within an assembly". So each capability's marker in the
/// spike is a non-generic interface derived from it (<c>IIncidentStore</c>, <c>IEvidenceStore</c>).
/// </summary>
public interface ICapabilityStore<TCapability> : IDocumentStore;

/// <summary>What the spike's capability handlers did - one log per capability, shared by every host of a scenario.</summary>
public sealed class CapabilityLogs(TimeProvider time)
{
    public HandledLog Incident { get; } = new("incident", time);

    public HandledLog Evidence { get; } = new("evidence", time);
}
