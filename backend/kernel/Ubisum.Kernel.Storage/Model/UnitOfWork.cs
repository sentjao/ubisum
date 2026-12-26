using Marten;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// What an owner's work queues into (Kernel spec 5.2): one Marten session, written only at the one commit that
/// <c>UnitOfWorkExecutor.ExecuteAsync</c> makes. No public constructor, no commit, no dispose. It is passed by the stack to
/// everything that writes (item 5): the runner's stream writes are here (4.3 step 6), a table's rows are written by its
/// <see cref="ITableWriter{TRow}"/> (5.1).
/// </summary>
public sealed class UnitOfWork
{
    /// <summary>
    /// The flow's marker (item 6): the outer unit of work's short description, or <c>null</c> outside one. One per
    /// process, not per capability, so a unit of work of one capability begun inside another's is caught too.
    /// </summary>
    private static readonly AsyncLocal<string?> _outer = new();

    internal UnitOfWork(IDocumentSession session)
    {
        Session = session;
    }

    /// <summary>The session the work queues into; nothing reaches the database before the commit (item 7).</summary>
    internal IDocumentSession Session { get; }

    /// <summary>
    /// Queues events for a stream at the version the decision was made on (4.3 steps 1, 6): <c>0</c> creates the stream,
    /// if it still does not exist — never a blind upsert. A stream another writer moved or created first makes the
    /// commit a <see cref="CommitOutcome.VersionConflict"/>.
    /// </summary>
    /// <param name="streamId">The stream.</param>
    /// <param name="loadedVersion">The version loaded; 0 when the stream had no events or is new.</param>
    /// <param name="events">At least one event.</param>
    public void Append(Guid streamId, long loadedVersion, IReadOnlyList<object> events)
    {
        ArgumentNullException.ThrowIfNull(events);
        ArgumentOutOfRangeException.ThrowIfNegative(loadedVersion);
        ArgumentOutOfRangeException.ThrowIfZero(events.Count);
        if (loadedVersion == 0)
        {
            Session.Events.StartStream(streamId, events);
        }
        else
        {
            // Marten takes the version after the append: ExpectedVersionOnServer = expectedVersion - events (9.64.1).
            Session.Events.Append(streamId, loadedVersion + events.Count, events);
        }
    }

    /// <summary>
    /// Queues the check of a stream the decision read and does not write (4.3 step 6): moved since, the commit is a
    /// <see cref="CommitOutcome.VersionConflict"/>, so an answer its state no longer supports is never committed.
    /// </summary>
    /// <param name="streamId">The stream.</param>
    /// <param name="loadedVersion">The version loaded; 0 when the stream had no events.</param>
    public void ConfirmVersion(Guid streamId, long loadedVersion)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(loadedVersion);
        // Marten's own "assert the version, append nothing", which its FetchForWriting uses too (9.64.1).
        var stream = Session.Events.Append(streamId, Array.Empty<object>());
        stream.ExpectedVersionOnServer = loadedVersion;
        stream.AlwaysEnforceConsistency = true;
    }

    /// <summary>
    /// Marks the flow as inside a unit of work until the returned scope is disposed. Synchronous on purpose: a value
    /// an async method sets is undone when it returns, while this one must reach the caller's <c>work</c>.
    /// </summary>
    /// <exception cref="NestedUnitOfWorkException">The flow is inside a unit of work already.</exception>
    internal static Inside Enter(string description)
    {
        if (_outer.Value is { } outer)
        {
            throw new NestedUnitOfWorkException(outer, description);
        }

        _outer.Value = description;
        return new Inside();
    }

    /// <summary>The flow's stay inside a unit of work; its end clears the marker.</summary>
    internal readonly struct Inside : IDisposable
    {
        public void Dispose() => _outer.Value = null;
    }
}
