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
/// Evidence's rule for the spike's poison message - what one generation's code gets wrong and the next one's fixes
/// (spike 58, item (3): a replay from the dead letters during a handover). A service, so that every host's handler chain
/// has the same shape (a chain's shape never depends on a host - point (5)).
/// </summary>
/// <param name="NegativeIsPoison">The bug: a request with a negative number always fails.</param>
public sealed record EvidenceRules(bool NegativeIsPoison)
{
    /// <summary>The code with the bug - every host but a scenario's fixed generation.</summary>
    public static EvidenceRules WithTheBug { get; } = new(true);

    /// <summary>The next generation's code, the bug fixed.</summary>
    public static EvidenceRules Fixed { get; } = new(false);
}

/// <summary>
/// Evidence's handler: records the request in Evidence's store. While <see cref="EvidenceRules.NegativeIsPoison"/>, a
/// request with a negative number is the spike's poison message - it always fails, to show where its dead letter lies.
/// </summary>
public static class EvidenceHandler
{
    public static void Handle(
        EvidenceRequested requested, Envelope envelope, IDocumentSession session, CapabilityLogs logs, EvidenceRules rules)
    {
        if (rules.NegativeIsPoison && requested.Number < 0)
        {
            throw new InvalidOperationException($"the spike's poison request {requested.Number}");
        }

        session.Store(new EvidenceRecord { Id = Guid.NewGuid(), Number = requested.Number });
        logs.Evidence.Record(requested.Number, envelope.Attempts);
    }
}

/// <summary>Evidence's start probe (spike 59, step 2): its own type, so that its handler and outbox are bound to Evidence's store.</summary>
public sealed record EvidenceStartProbe(Guid Id) : IStartProbe;

/// <summary>The Kernel's probe handler, for Evidence.</summary>
public static class EvidenceStartProbeHandler
{
    public static void Handle(EvidenceStartProbe probe, IDocumentSession session, HandledProbes handled) =>
        StartProbeReceipt.Record(probe, session, handled);
}
