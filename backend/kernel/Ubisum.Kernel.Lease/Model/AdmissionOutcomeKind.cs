namespace Ubisum.Kernel.Lease;

/// <summary>How the replica's way to admission ended (Kernel spec 4.11, the lease, item 3).</summary>
public enum AdmissionOutcomeKind
{
    /// <summary>Its own generation is Active and it holds the shared lock: the gate may open.</summary>
    Admitted = 1,

    /// <summary>A newer generation is current: it holds nothing, processes nothing, and waits to be stopped.</summary>
    Stale = 2,
}
