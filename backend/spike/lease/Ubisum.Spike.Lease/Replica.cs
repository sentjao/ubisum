namespace Ubisum.Spike.Lease;

/// <summary>
/// One fake replica: a label for the log (A1, B2 ...) and its generation's identity (Kernel spec 4.11,
/// "The generation", items 1-2): the stamp (KERNEL_GENERATION), the revision's name our Bicep set
/// (<see cref="Revision"/>, KERNEL_REVISION) and the image tag. Replicas of one revision share the stamp and the
/// revision; only the label differs.
/// </summary>
public sealed record Replica(string Name, string Stamp, string Revision, string AppVersion)
{
    /// <summary>
    /// The revision's name the platform gave it (CONTAINER_APP_REVISION) - equal to <see cref="Revision"/> for a
    /// revision our Bicep made; another, random suffix for one created outside it (the portal's "Create new
    /// revision", <c>az containerapp update --image</c>, <c>az containerapp revision copy</c>), which copies the
    /// template with its KERNEL_GENERATION and KERNEL_REVISION.
    /// </summary>
    public string PlatformRevision { get; init; } = Revision;
}
