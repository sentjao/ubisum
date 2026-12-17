namespace Ubisum.Kernel.Lease;

/// <summary>
/// The replica's own generation (Kernel spec 4.11, "The generation", items 1–2), from its environment: the stamp
/// (<c>KERNEL_GENERATION</c>), the revision's name our Bicep set (<c>KERNEL_REVISION</c>), the name the platform gave
/// it (<c>CONTAINER_APP_REVISION</c>) and the image tag. Replicas of one revision share all four. Without Azure (tests,
/// a local run) they come from configuration, and the start fails without them.
/// </summary>
/// <param name="Stamp">The deployment's time: generations are ordered by it.</param>
/// <param name="Revision">The revision's name as our Bicep derived it from the stamp.</param>
/// <param name="PlatformRevision">
/// The revision's name as the platform gave it — equal to <paramref name="Revision"/> for a revision our Bicep made;
/// another, random suffix for one created outside it (the portal, <c>az containerapp update --image</c>,
/// <c>az containerapp revision copy</c>), which copies the template with our two variables.
/// </param>
/// <param name="AppVersion">The image tag: an older tag after a newer one shows a rollback.</param>
public sealed record OwnGeneration(
    GenerationStamp Stamp,
    string Revision,
    string PlatformRevision,
    string AppVersion);
