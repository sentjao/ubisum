using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The decision as the runner's answer, after the kind's check (Kernel spec 4.2, 4.3).</summary>
public sealed class DecisionExtensionsTests
{
    private static readonly Guid _stream = new("01935b6e-1c2d-7a00-8000-000000000012");

    [Fact]
    public void An_acceptance_is_done() =>
        Assert.Equal(
            new HandlingResult.Done(),
            Decision<CounterMoved>.Accept().Append(_stream, new CounterMoved(1)).ToHandlingResult(InputKind.Fact));

    [Fact]
    public void An_already_so_carries_its_code_s_literal() =>
        Assert.Equal(
            new HandlingResult.AlreadySo("AlreadyReached"),
            Decision<CounterMoved>.AlreadySo(CounterCode.AlreadyReached).ToHandlingResult(InputKind.Command));

    [Fact]
    public void A_refusal_carries_its_code_s_literal() =>
        Assert.Equal(
            new HandlingResult.Rejected("OverLimit"),
            Decision<CounterMoved>.Reject(CounterCode.OverLimit).ToHandlingResult(InputKind.Command));

    [Fact]
    public void A_refused_fact_is_an_error() =>
        Assert.Throws<InvalidOperationException>(
            () => Decision<CounterMoved>.Reject(CounterCode.OverLimit).ToHandlingResult(InputKind.Fact));

    [Fact]
    public void A_quarantined_command_is_an_error() =>
        Assert.Throws<InvalidOperationException>(
            () => Decision<CounterMoved>.Quarantine("a bug").ToHandlingResult(InputKind.Command));

    [Fact]
    public void A_quarantine_is_not_stored_yet()
    {
        Assert.Throws<NotSupportedException>(
            () => Decision<CounterMoved>.Quarantine("a bug").ToHandlingResult(InputKind.Fact));
        Assert.Throws<NotSupportedException>(
            () => Decision<CounterMoved>.Accept().QuarantinePart("items[4]", "a bug").ToHandlingResult(InputKind.Fact));
    }
}
