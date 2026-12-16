namespace Ubisum.Kernel.Lease;

/// <summary>A generation's state in <c>kernel_generations</c>, stored as its name (Kernel spec 4.11, "The generation").</summary>
public enum GenerationState
{
    /// <summary>Started and ready, waiting in the candidate loop: the hot standby.</summary>
    Registered = 1,

    /// <summary>Its leader holds the exclusive lock and runs the post-lease steps; current.</summary>
    Activating = 2,

    /// <summary>Every post-lease step done; its replicas admitted under the shared lock; current.</summary>
    Active = 3,

    /// <summary>A newer generation took over.</summary>
    Superseded = 4,
}
