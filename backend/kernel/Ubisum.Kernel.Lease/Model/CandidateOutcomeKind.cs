namespace Ubisum.Kernel.Lease;

/// <summary>How the candidate loop ended for this replica (Kernel spec 4.11, the lease, item 3).</summary>
public enum CandidateOutcomeKind
{
    /// <summary>Holds the exclusive lock: records Activating and runs the post-lease steps (row 1.7).</summary>
    Leader = 1,

    /// <summary>Holds the shared lock, its generation Active: its gate opens.</summary>
    Admitted = 2,

    /// <summary>A newer generation is current: holds nothing, processes nothing, waits to be stopped.</summary>
    Stale = 3,
}
