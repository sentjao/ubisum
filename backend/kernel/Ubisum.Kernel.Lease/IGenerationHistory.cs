namespace Ubisum.Kernel.Lease;

/// <summary>
/// The replica's read of <c>kernel.kernel_generations</c>, on the lease's own session (Kernel spec 4.11, "The
/// generation", item 3; the lease, item 3). An interface, so that the candidate loop is unit-tested against a mock
/// (1.7). The writes are <see cref="IGenerationWrites"/>.
/// </summary>
public interface IGenerationHistory
{
    /// <summary>The current generation: the newest row Activating or Active; null when there is none.</summary>
    Task<CurrentGeneration?> ReadCurrentAsync(CancellationToken cancellationToken);
}
