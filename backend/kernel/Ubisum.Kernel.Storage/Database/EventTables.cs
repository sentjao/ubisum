using Marten;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Marten's event tables, in every capability's database, one without events of its own too: the runner reads the stream
/// of every input and confirms its version at the commit (Kernel spec 4.3), though the stream may not exist.
/// </summary>
internal static class EventTables
{
    /// <summary>
    /// Marten makes the tables only for a store that knows an event type (9.64.1, <c>EventGraph.IsActive</c>). So every
    /// store knows this one, which nobody appends.
    /// </summary>
    public static void DeclareIn(StoreOptions options) =>
        options.Events.AddEventType<NeverAppended>();

    private sealed record NeverAppended;
}
