using Marten;
using Marten.Services;
using Ubisum.Spike.Wolverine.Capabilities.Incident;

namespace Ubisum.Spike.Wolverine.Capabilities;

/// <summary>
/// A scenario's hold of Incident's handling around its commit (spike 58, items (1) and (2)) - only in the spike. A Marten
/// session listener on Incident's store, holding the incidents it is given by number:
/// <list type="bullet">
/// <item><see cref="Phase.BeforeCommit"/> - in <c>BeforeSaveChangesAsync</c>: nothing committed, the input still
/// <c>Incoming</c> in Incident's inbox, owned by this node - a message in flight.</item>
/// <item><see cref="Phase.AfterCommit"/> - in <c>AfterCommitAsync</c>: Marten calls its listeners after the database
/// commit, in the order they were added, and the store's own listeners are added when the session opens - before
/// Wolverine adds its own (<c>FlushOutgoingMessagesOnCommit</c>, which sends the outbox's messages). So the transaction is
/// committed, the outbox row written, nothing sent - a committed, unsent outbox.</item>
/// </list>
/// Held, it reports the hold and never returns - the scenario kills the process there. Registered in every host, armed
/// only by its scenario; it is the store's configuration, not a handler chain's, so the pre-generated handler code is
/// unchanged.
/// </summary>
/// <param name="holds">The incidents to hold, by number, and where.</param>
/// <param name="held">Called once per hold - the replica writes its stdout line.</param>
public sealed class CommitHold(IReadOnlyDictionary<int, CommitHold.Phase> holds, Action<int, CommitHold.Phase> held)
    : DocumentSessionListenerBase
{
    /// <summary>Where Incident's handling is held.</summary>
    public enum Phase
    {
        BeforeCommit,
        AfterCommit,
    }

    /// <summary>Never holds.</summary>
    public static CommitHold Disarmed { get; } = new(new Dictionary<int, Phase>(), (_, _) => { });

    public override Task BeforeSaveChangesAsync(IDocumentSession session, CancellationToken token) =>
        HoldAsync(session.PendingChanges.AllChangedFor<IncidentRecord>(), Phase.BeforeCommit);

    public override Task AfterCommitAsync(IDocumentSession session, IChangeSet commit, CancellationToken token) =>
        HoldAsync(commit.Inserted.Concat(commit.Updated).OfType<IncidentRecord>(), Phase.AfterCommit);

    private async Task HoldAsync(IEnumerable<IncidentRecord> incidents, Phase phase)
    {
        var number = incidents.Select(incident => (int?)incident.Number)
            .FirstOrDefault(n => holds.TryGetValue(n!.Value, out var where) && where == phase);
        if (number is null)
        {
            return;
        }

        held(number.Value, phase);
        await Task.Delay(Timeout.Infinite, CancellationToken.None);
    }
}
