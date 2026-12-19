namespace Ubisum.Kernel.Lease;

/// <summary>
/// The current generation as read under a lock: the newest row <see cref="GenerationState.Activating"/> or
/// <see cref="GenerationState.Active"/> (Kernel spec 4.11, "The generation", item 3).
/// </summary>
public sealed record CurrentGeneration(GenerationStamp Stamp, GenerationState State)
{
    public override string ToString() => $"{Stamp} {State}";
}
