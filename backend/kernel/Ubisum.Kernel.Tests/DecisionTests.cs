using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Tests;

/// <summary>The decision, its factories and its checks (Kernel spec 4.1, 4.2, 4.9).</summary>
public sealed class DecisionTests
{
    private abstract record CounterEvent;

    private sealed record CountedUp(int By) : CounterEvent;

    private sealed record Reset : CounterEvent;

    private enum CounterCode
    {
        [JsonStringEnumMemberName("AlreadyZero")] AlreadyZero = 1,
        [JsonStringEnumMemberName("Overflow")] Overflow = 2,
    }

    private static readonly Guid S12 = new("01935b6e-1c2d-7a00-8000-000000000012");
    private static readonly Guid S13 = new("01935b6e-1c2d-7a00-8000-000000000013");

    [Fact]
    public void An_append_to_an_existing_stream_and_a_new_stream_in_one_decision()
    {
        var accepted = Decision<CounterEvent>.Accept()
            .Append(S12, expectedVersion: 7, new Reset())
            .Start(S13, new CountedUp(1), new CountedUp(2));

        Assert.Equal([S12, S13], accepted.Writes.Select(w => w.StreamId));
        Assert.Equal(7, accepted.Writes[0].ExpectedVersion);
        Assert.False(accepted.Writes[0].StartsStream);
        Assert.True(accepted.Writes[1].StartsStream);
        Assert.Equal(2, accepted.Writes[1].Events.Count);
        Assert.Empty(accepted.QuarantinedParts);
        Assert.Null(accepted.AlreadySoCode);
    }

    [Fact]
    public void Each_step_is_a_new_decision()
    {
        var empty = Decision<CounterEvent>.Accept();

        _ = empty.Append(S12, 7, new Reset());

        Assert.Empty(empty.Writes);
    }

    [Fact]
    public void Two_writes_to_one_stream_are_refused() =>
        Assert.Throws<InvalidOperationException>(() =>
            Decision<CounterEvent>.Accept().Append(S12, 7, new Reset()).Start(S12, new Reset()));

    [Fact]
    public void A_write_without_events_is_refused() =>
        Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Accept().Append(S12, 7));

    [Fact]
    public void A_write_to_the_empty_stream_is_refused() =>
        Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Accept().Start(Guid.Empty, new Reset()));

    [Theory]
    [InlineData(0)]
    [InlineData(-1)]
    public void An_append_needs_the_version_of_an_existing_stream(long version) =>
        Assert.Throws<ArgumentOutOfRangeException>(() => Decision<CounterEvent>.Accept().Append(S12, version, new Reset()));

    [Fact]
    public void Already_so_writes_nothing()
    {
        var accepted = Decision<CounterEvent>.AlreadySo(CounterCode.AlreadyZero);

        Assert.Empty(accepted.Writes);
        Assert.Equal(CounterCode.AlreadyZero, accepted.AlreadySoCode);
    }

    [Fact]
    public void A_write_after_already_so_is_refused() =>
        Assert.Throws<InvalidOperationException>(() =>
            Decision<CounterEvent>.AlreadySo(CounterCode.AlreadyZero).Append(S12, 7, new Reset()));

    [Fact]
    public void Already_so_has_a_code() => Assert.Throws<ArgumentNullException>(() => Decision<CounterEvent>.AlreadySo(null!));

    [Fact]
    public void A_part_is_quarantined_beside_a_write()
    {
        var accepted = Decision<CounterEvent>.Accept()
            .Append(S12, 7, new Reset())
            .QuarantinePart("items[4]", "seq after INCIDENT_CLOSED 12");

        var part = Assert.Single(accepted.QuarantinedParts);
        Assert.Equal("items[4]", part.Path);
        Assert.Single(accepted.Writes);
    }

    [Theory]
    [InlineData("", "a reason")]
    [InlineData("items[4]", " ")]
    public void A_quarantined_part_has_a_path_and_a_reason(string path, string reason) =>
        Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Accept().QuarantinePart(path, reason));

    [Fact]
    public void A_refusal_has_a_code() => Assert.Throws<ArgumentNullException>(() => Decision<CounterEvent>.Reject(null!));

    [Fact]
    public void A_quarantine_has_a_reason() => Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Quarantine(""));

    [Theory]
    [InlineData(InputKind.Command, true)]
    [InlineData(InputKind.Fact, false)]
    public void Only_a_command_is_refused(InputKind kind, bool allowed) =>
        Assert.Equal(allowed, Decision<CounterEvent>.Reject(CounterCode.Overflow).IsAllowedFor(kind));

    [Theory]
    [InlineData(InputKind.Command, false)]
    [InlineData(InputKind.Fact, true)]
    public void Only_a_fact_is_quarantined(InputKind kind, bool allowed) =>
        Assert.Equal(allowed, Decision<CounterEvent>.Quarantine("incident number outside INCIDENT").IsAllowedFor(kind));

    [Theory]
    [InlineData(InputKind.Command)]
    [InlineData(InputKind.Fact)]
    public void Any_input_is_accepted(InputKind kind) => Assert.True(Decision<CounterEvent>.Accept().IsAllowedFor(kind));
}
