using Marten;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Capabilities.Incident;

/// <summary>The capability X of the spike: its marker, its business message, its document, its handler.</summary>
public sealed class IncidentCapability;

/// <summary>Incident's own store's marker: non-generic, so that Marten's class for it has a name of its own.</summary>
public interface IIncidentStore : ICapabilityStore<IncidentCapability>;

/// <summary>A business message of the capability Incident.</summary>
public sealed record IncidentReported(int Number);

/// <summary>Incident's own document, written in its own database by the handler's transaction.</summary>
public sealed class IncidentRecord
{
    public Guid Id { get; set; }

    public int Number { get; set; }
}

/// <summary>
/// Incident's handler: records the incident in Incident's store and asks Evidence - a message from one capability to
/// another (X → Y), sent through Wolverine's outbox in the same transaction (Wolverine's transactional middleware on
/// Incident's store).
/// </summary>
public static class IncidentHandler
{
    public static EvidenceRequested Handle(IncidentReported reported, Envelope envelope, IDocumentSession session, CapabilityLogs logs)
    {
        session.Store(new IncidentRecord { Id = Guid.NewGuid(), Number = reported.Number });
        logs.Incident.Record(reported.Number, envelope.Attempts);
        return new EvidenceRequested(reported.Number);
    }
}
