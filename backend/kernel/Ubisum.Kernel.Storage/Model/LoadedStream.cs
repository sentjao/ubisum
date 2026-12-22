namespace Ubisum.Kernel.Storage;

/// <summary>A stream as one snapshot saw it (Kernel spec 4.3 step 1): the base of a decision.</summary>
/// <param name="StreamId">The stream.</param>
/// <param name="Version">Its last event's version; 0 when it has no events, so does not exist yet.</param>
/// <param name="Events">Its events' data, in their order.</param>
public sealed record LoadedStream(Guid StreamId, long Version, IReadOnlyList<object> Events);
