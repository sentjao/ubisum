using Marten;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Capabilities.Evidence;

/// <summary>The capability Y of the spike: its marker, its business message, its document, its handler.</summary>
public sealed class EvidenceCapability;

/// <summary>Evidence's own store's marker: non-generic, so that Marten's class for it has a name of its own.</summary>
public interface IEvidenceStore : ICapabilityStore<EvidenceCapability>;

/// <summary>A business message of the capability Evidence, sent by Incident.</summary>
public sealed record EvidenceRequested(int Number);

/// <summary>Evidence's own document, written in its own database by the handler's transaction.</summary>
public sealed class EvidenceRecord
{
    public Guid Id { get; set; }

    public int Number { get; set; }
}

/// <summary>
/// Evidence's handler: records the request in Evidence's store. A request with a negative number is the spike's poison
/// message - it always fails, to show where its dead letter lies.
/// </summary>
public static class EvidenceHandler
{
    public static void Handle(EvidenceRequested requested, Envelope envelope, IDocumentSession session, CapabilityLogs logs)
    {
        if (requested.Number < 0)
        {
            throw new InvalidOperationException($"the spike's poison request {requested.Number}");
        }

        session.Store(new EvidenceRecord { Id = Guid.NewGuid(), Number = requested.Number });
        logs.Evidence.Record(requested.Number, envelope.Attempts);
    }
}
