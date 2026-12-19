namespace Ubisum.Kernel.Lease;

/// <summary>
/// The replica's writes of <c>kernel.kernel_generations</c>, on the lease's own session (Kernel spec 4.11, "The
/// generation", item 4; the lease, items 2–3): the registration at start and the activation's two. An interface of
/// its own, so that the activation is unit-tested against a mock — and since a member added to the published
/// <see cref="IGenerationHistory"/> would break its implementers (Package Validation, CP0006).
/// </summary>
public interface IGenerationWrites
{
    /// <summary>
    /// The registration at start (4.11, "The generation", item 4): the replica's row inserted if its stamp is absent
    /// (<c>Registered</c>), then read back. A row already <c>Activating</c> or <c>Active</c> is never touched. Refused —
    /// <see cref="StartRefusedException"/> — by <see cref="Registration.FindRefusal"/>; a refused start keeps its row.
    /// </summary>
    Task RegisterAsync(OwnGeneration own, CancellationToken cancellationToken);

    /// <summary>
    /// The leader's first write under the exclusive lock: the older current generation <c>Superseded</c>, its own
    /// <c>Activating</c> — its first <c>Activating</c> time kept when the steps run again.
    /// </summary>
    Task RecordActivatingAsync(GenerationStamp own, CancellationToken cancellationToken);

    /// <summary>The leader's last write, after every post-lease step: its own generation <c>Active</c>.</summary>
    Task RecordActiveAsync(GenerationStamp own, CancellationToken cancellationToken);
}
