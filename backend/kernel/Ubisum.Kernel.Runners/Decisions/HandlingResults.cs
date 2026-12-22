using System.Diagnostics;
using Ubisum.Kernel.Diagnostics;

namespace Ubisum.Kernel.Runners;

/// <summary>The runner's answer from the decision, and the outcome line's word for the answer; pure.</summary>
internal static class HandlingResults
{
    /// <summary>
    /// The answer a decision becomes once committed (Kernel spec 4.3), after the kind's check (4.2).
    /// </summary>
    /// <exception cref="InvalidOperationException">A refused fact or a quarantined command: an error, not a decision.</exception>
    /// <exception cref="NotSupportedException">A quarantine: stored from plan row 1.24.</exception>
    public static HandlingResult Of<TEvent>(Decision<TEvent> decision, InputKind kind)
    {
        ArgumentNullException.ThrowIfNull(decision);
        if (!decision.IsAllowedFor(kind))
        {
            throw new InvalidOperationException(
                $"A {kind} was decided {decision.GetType().Name}: a fact is never refused and a command never quarantined "
                + "(Kernel spec 4.2)");
        }

        return decision switch
        {
            Rejected<TEvent> rejected => new HandlingResult.Rejected(rejected.Code.Literal),
            Quarantined<TEvent> or Accepted<TEvent> { QuarantinedParts.Count: > 0 } => throw new NotSupportedException(
                "The decision quarantines, and the quarantine is not stored yet (plan row 1.24): nothing is committed"),
            Accepted<TEvent> { AlreadySoCode: { } code } => new HandlingResult.AlreadySo(code.Literal),
            Accepted<TEvent> => new HandlingResult.Done(),
            _ => throw new UnreachableException(),
        };
    }

    /// <summary>The answer in the outcome line and on the span (8.2).</summary>
    public static Outcome OutcomeOf(HandlingResult result) =>
        result switch
        {
            HandlingResult.Done or HandlingResult.AlreadySo => Outcome.Accepted,
            HandlingResult.AlreadyDone => Outcome.Duplicate,
            HandlingResult.Rejected => Outcome.Refused,
            HandlingResult.Quarantined => Outcome.Quarantined,
            _ => throw new UnreachableException(),
        };
}
