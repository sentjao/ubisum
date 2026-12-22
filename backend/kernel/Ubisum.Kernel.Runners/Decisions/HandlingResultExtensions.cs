using System.Diagnostics;
using Ubisum.Kernel.Diagnostics;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// The outcome line's word for the runner's answer; pure. Not a method of the answer: <see cref="Outcome"/> is in
/// <c>Diagnostics</c>, which itself references <c>Ubisum.Kernel</c>.
/// </summary>
internal static class HandlingResultExtensions
{
    /// <summary>The answer in the outcome line and on the span (Kernel spec 8.2).</summary>
    public static Outcome ToOutcome(this HandlingResult result) =>
        result switch
        {
            HandlingResult.Done or HandlingResult.AlreadySo => Outcome.Accepted,
            HandlingResult.AlreadyDone => Outcome.Duplicate,
            HandlingResult.Rejected => Outcome.Refused,
            HandlingResult.Quarantined => Outcome.Quarantined,
            HandlingResult.KeyReused => Outcome.KeyReused,
            _ => throw new UnreachableException(),
        };
}
