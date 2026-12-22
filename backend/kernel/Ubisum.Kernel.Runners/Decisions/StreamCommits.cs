using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// Which version each stream of an acceptance is committed at (Kernel spec 4.3 steps 1, 6; the author, 22.12) — the
/// runner's rule, never the decider's:
/// <list type="bullet">
/// <item>the stream loaded, with events: the version loaded;</item>
/// <item>the stream loaded, with none: 0 — created, if it still does not exist;</item>
/// <item>an ID given out by <see cref="DecisionContext.NewStreamId"/>: 0, a new stream;</item>
/// <item>any other ID: the decider's bug;</item>
/// <item>the stream loaded and not written: its version confirmed, so no answer is committed on a stale state.</item>
/// </list>
/// </summary>
internal static class StreamCommits
{
    /// <exception cref="InvalidOperationException">A write names a stream the decision neither read nor started.</exception>
    public static IReadOnlyList<StreamCommit> Of<TEvent>(
        Accepted<TEvent> accepted,
        LoadedStream loaded,
        IReadOnlyCollection<Guid> newStreamIds)
        where TEvent : notnull
    {
        var commits = accepted.Appends.Select(append => new StreamCommit(
            append.StreamId,
            VersionOf(append.StreamId, loaded, newStreamIds),
            [.. append.Events.Cast<object>()]));
        return accepted.Appends.Any(append => append.StreamId == loaded.StreamId)
            ? [.. commits]
            : [.. commits, new StreamCommit(loaded.StreamId, loaded.Version, [])];
    }

    private static long VersionOf(Guid streamId, LoadedStream loaded, IReadOnlyCollection<Guid> newStreamIds)
    {
        if (streamId == loaded.StreamId)
        {
            return loaded.Version;
        }

        return newStreamIds.Contains(streamId)
            ? 0
            : throw new InvalidOperationException(
                $"The decision appends to the stream {streamId}, which it neither read ({loaded.StreamId}) nor started by "
                + "DecisionContext.NewStreamId: a bug of the decider's (Kernel spec 4.3 step 1)");
    }
}
