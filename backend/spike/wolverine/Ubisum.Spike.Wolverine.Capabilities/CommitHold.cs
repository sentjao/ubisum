using Marten;
using Marten.Services;

namespace Ubisum.Spike.Wolverine.Capabilities;

/// <summary>
/// A scenario's hold between Incident's commit and the send of its outbox (spike 58, item (1): "a committed, unsent
/// outbox") - only in the spike. A Marten session listener on Incident's store: Marten calls its listeners'
/// <c>AfterCommitAsync</c> after the database commit, in the order they were added, and the store's own listeners are
/// added when the session opens - before Wolverine adds its own (<c>FlushOutgoingMessagesOnCommit</c>, which sends the
/// outbox's messages). So, armed, it reports the commit and never returns: the transaction is committed, the outbox row
/// written, nothing sent - and the scenario kills the process there. Registered in every host, armed only by its
/// scenario; it is the store's configuration, not a handler chain's, so the pre-generated handler code is unchanged.
/// </summary>
/// <param name="committed">Called once per commit while armed - the replica writes its stdout line.</param>
public sealed class CommitHold(Action? committed) : DocumentSessionListenerBase
{
    /// <summary>Never holds.</summary>
    public static CommitHold Disarmed { get; } = new(null);

    public override async Task AfterCommitAsync(IDocumentSession session, IChangeSet commit, CancellationToken token)
    {
        if (committed is null)
        {
            return;
        }

        committed();
        await Task.Delay(Timeout.Infinite, CancellationToken.None);
    }
}
