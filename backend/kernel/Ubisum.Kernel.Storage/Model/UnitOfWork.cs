using Marten;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// What an owner's work queues into (Kernel spec 5.2): one Marten session, written only at the one commit that
/// <c>UnitOfWorkExecutor.ExecuteAsync</c> makes. No public constructor, no commit, no dispose. It is passed by the stack to
/// everything that writes (item 5); the writers come with plan row 1.10a.
/// </summary>
public sealed class UnitOfWork
{
    /// <summary>
    /// The flow's marker (item 6): the outer unit of work's short description, or <c>null</c> outside one. One per
    /// process, not per capability, so a unit of work of one capability begun inside another's is caught too.
    /// </summary>
    private static readonly AsyncLocal<string?> Outer = new();

    internal UnitOfWork(IDocumentSession session)
    {
        Session = session;
    }

    /// <summary>The session the work queues into; nothing reaches the database before the commit (item 7).</summary>
    internal IDocumentSession Session { get; }

    /// <summary>
    /// Marks the flow as inside a unit of work until the returned scope is disposed. Synchronous on purpose: a value
    /// an async method sets is undone when it returns, while this one must reach the caller's <c>work</c>.
    /// </summary>
    /// <exception cref="NestedUnitOfWorkException">The flow is inside a unit of work already.</exception>
    internal static Inside Enter(string description)
    {
        if (Outer.Value is { } outer)
        {
            throw new NestedUnitOfWorkException(outer, description);
        }

        Outer.Value = description;
        return new Inside();
    }

    /// <summary>The flow's stay inside a unit of work; its end clears the marker.</summary>
    internal readonly struct Inside : IDisposable
    {
        public void Dispose() => Outer.Value = null;
    }
}
