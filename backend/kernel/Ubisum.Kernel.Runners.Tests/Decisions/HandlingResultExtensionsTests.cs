using Ubisum.Kernel.Diagnostics;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The runner's answer as the outcome line's word (Kernel spec 8.2).</summary>
public sealed class HandlingResultExtensionsTests
{
    public static TheoryData<HandlingResult, Outcome> Answers => new()
    {
        { new HandlingResult.Done(), Outcome.Accepted },
        { new HandlingResult.AlreadySo("AlreadyReached"), Outcome.Accepted },
        { new HandlingResult.AlreadyDone(), Outcome.Duplicate },
        { new HandlingResult.Rejected("OverLimit"), Outcome.Refused },
        { new HandlingResult.Quarantined("a bug"), Outcome.Quarantined },
        { new HandlingResult.KeyReused("Ubisum.Another"), Outcome.KeyReused },
    };

    [Theory]
    [MemberData(nameof(Answers))]
    public void Each_answer_has_its_outcome(HandlingResult result, Outcome outcome) =>
        Assert.Equal(outcome, result.ToOutcome());
}
