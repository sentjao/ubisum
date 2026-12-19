namespace Ubisum.Kernel.Lease;

/// <summary>
/// How the replica's way to admission ended, and the lease it keeps — a method that keeps a resource says so in what
/// it returns: <see cref="Lease"/> is the caller's to dispose at the stop.
/// </summary>
public sealed record AdmissionOutcome(AdmissionOutcomeKind Kind, AdmittedLease? Lease)
{
    public static readonly AdmissionOutcome Stale = new(AdmissionOutcomeKind.Stale, null);

    public static AdmissionOutcome Admitted(AdmittedLease lease) => new(AdmissionOutcomeKind.Admitted, lease);
}
