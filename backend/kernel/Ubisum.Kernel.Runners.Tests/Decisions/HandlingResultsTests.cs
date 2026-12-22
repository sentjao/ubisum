using Ubisum.Kernel.Diagnostics;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The decision as the runner's answer, after the kind's check (Kernel spec 4.2, 4.3).</summary>
public sealed class HandlingResultsTests
{
    private static readonly Guid Stream = new("01935b6e-1c2d-7a00-8000-000000000012");

    [Fact]
    public void An_acceptance_is_done() =>
        Assert.Equal(
            new HandlingResult.Done(),
            HandlingResults.Of(Decision<CounterMoved>.Accept().Append(Stream, new CounterMoved(1)), InputKind.Fact));

    [Fact]
    public void An_already_so_carries_its_code_s_literal() =>
        Assert.Equal(
            new HandlingResult.AlreadySo("AlreadyReached"),
            HandlingResults.Of(Decision<CounterMoved>.AlreadySo(CounterCode.AlreadyReached), InputKind.Command));

    [Fact]
    public void A_refusal_carries_its_code_s_literal() =>
        Assert.Equal(
            new HandlingResult.Rejected("OverLimit"),
            HandlingResults.Of(Decision<CounterMoved>.Reject(CounterCode.OverLimit), InputKind.Command));

    [Fact]
    public void A_refused_fact_is_an_error() =>
        Assert.Throws<InvalidOperationException>(
            () => HandlingResults.Of(Decision<CounterMoved>.Reject(CounterCode.OverLimit), InputKind.Fact));

    [Fact]
    public void A_quarantined_command_is_an_error() =>
        Assert.Throws<InvalidOperationException>(
            () => HandlingResults.Of(Decision<CounterMoved>.Quarantine("a bug"), InputKind.Command));

    [Fact]
    public void A_quarantine_is_not_stored_yet()
    {
        Assert.Throws<NotSupportedException>(
            () => HandlingResults.Of(Decision<CounterMoved>.Quarantine("a bug"), InputKind.Fact));
        Assert.Throws<NotSupportedException>(
            () => HandlingResults.Of(Decision<CounterMoved>.Accept().QuarantinePart("items[4]", "a bug"), InputKind.Fact));
    }

    public static TheoryData<HandlingResult, Outcome> Answers => new()
    {
        { new HandlingResult.Done(), Outcome.Accepted },
        { new HandlingResult.AlreadySo("AlreadyReached"), Outcome.Accepted },
        { new HandlingResult.AlreadyDone(), Outcome.Duplicate },
        { new HandlingResult.Rejected("OverLimit"), Outcome.Refused },
        { new HandlingResult.Quarantined("a bug"), Outcome.Quarantined },
    };

    [Theory]
    [MemberData(nameof(Answers))]
    public void Each_answer_has_its_outcome(HandlingResult result, Outcome outcome) =>
        Assert.Equal(outcome, HandlingResults.OutcomeOf(result));
}
