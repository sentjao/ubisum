namespace Ubisum.Spike.Lease;

/// <summary>
/// One fake replica: a label for the log (A1, B2 ...) and its generation's identity (Kernel spec 4.11,
/// "The generation", items 1-2): the stamp (KERNEL_GENERATION), the revision's name and the image tag.
/// Replicas of one revision share the stamp and the revision; only the label differs.
/// </summary>
public sealed record Replica(string Name, string Stamp, string Revision, string AppVersion);
