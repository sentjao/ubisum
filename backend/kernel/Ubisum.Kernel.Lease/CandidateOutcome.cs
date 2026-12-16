namespace Ubisum.Kernel.Lease;

/// <summary>
/// How the loop ended and the lock it kept — its handle, which the caller now owns and disposes: the exclusive one for
/// the leader, the shared one when admitted, none when stale (HLD 3.1 principle 12: a method that keeps a resource says
/// so in what it returns).
/// </summary>
public sealed record CandidateOutcome(CandidateOutcomeKind Kind, LeaseLock? Lock)
{
    public static readonly CandidateOutcome Stale = new(CandidateOutcomeKind.Stale, null);

    public static CandidateOutcome Leader(LeaseLock exclusive) => new(CandidateOutcomeKind.Leader, exclusive);

    public static CandidateOutcome Admitted(LeaseLock shared) => new(CandidateOutcomeKind.Admitted, shared);
}
