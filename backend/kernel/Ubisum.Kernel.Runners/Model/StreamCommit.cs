namespace Ubisum.Kernel.Runners;

/// <summary>
/// What the one commit does to one stream (Kernel spec 4.3 step 6): appends its events at the version the decision was
/// made on or, with no events, only confirms that version.
/// </summary>
/// <param name="StreamId">The stream.</param>
/// <param name="LoadedVersion">The version loaded; 0 for a stream with no events, which is created if it still is not there.</param>
/// <param name="Events">The events' data; empty for a stream read and not written.</param>
internal sealed record StreamCommit(Guid StreamId, long LoadedVersion, IReadOnlyList<object> Events);
