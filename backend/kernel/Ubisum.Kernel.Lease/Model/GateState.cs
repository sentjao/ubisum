namespace Ubisum.Kernel.Lease;

/// <summary>
/// What was done to a capability's gate (Kernel spec 4.11, the gate). The lost lease is not a state: the open or closed
/// gate asks the lease itself.
/// </summary>
internal enum GateState
{
    /// <summary>Not yet open: the replica is a candidate, runs its post-lease steps, or is stale.</summary>
    NotYetOpen = 0,

    /// <summary>Opened by the lease's run, right after the admission.</summary>
    Open = 1,

    /// <summary>Closed at the host's stop, having been open.</summary>
    Closed = 2,

    /// <summary>The host stopped before the gate opened; it never will.</summary>
    NeverOpened = 3,
}
