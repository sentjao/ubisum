using System.Text.Json.Serialization;
using static Ubisum.Kernel.Decision<Ubisum.Kernel.Tests.DecisionTests.CounterEvent>;

namespace Ubisum.Kernel.Tests;

/// <summary>The decision and its checks (Kernel spec 4.1, 4.2, 4.9).</summary>
public sealed class DecisionTests
{
    public sealed record CounterEvent(int By);

    public enum CounterCode
    {
        [JsonStringEnumMemberName("AlreadyZero")] AlreadyZero = 1,
        [JsonStringEnumMemberName("Overflow")] Overflow = 2,
    }

    private static readonly Guid S12 = new("01935b6e-1c2d-7a00-8000-000000000012");
    private static readonly Guid S13 = new("01935b6e-1c2d-7a00-8000-000000000013");
    private static readonly CounterEvent Up = new(1);

    [Fact]
    public void A_write_to_an_existing_stream_and_a_new_stream_in_one_decision()
    {
        var accepted = new Accepted([new Append(S12, 7, [Up]), new Start(S13, [Up, Up])]);

        Assert.Equal([S12, S13], accepted.Writes.Select(w => w.StreamId));
        Assert.Equal(7, Assert.IsType<Append>(accepted.Writes[0]).ExpectedVersion);
        Assert.Empty(accepted.QuarantinedParts);
        Assert.Null(accepted.AlreadySo);
    }

    [Fact]
    public void Two_writes_to_one_stream_are_refused() =>
        Assert.Throws<ArgumentException>(() => new Accepted([new Append(S12, 7, [Up]), new Start(S12, [Up])]));

    [Fact]
    public void A_write_without_events_is_refused() =>
        Assert.Throws<ArgumentException>(() => new Append(S12, 7, []));

    [Fact]
    public void A_write_to_the_empty_stream_is_refused() =>
        Assert.Throws<ArgumentException>(() => new Start(Guid.Empty, [Up]));

    [Theory]
    [InlineData(0)]
    [InlineData(-1)]
    public void An_append_needs_the_version_of_an_existing_stream(long version) =>
        Assert.Throws<ArgumentOutOfRangeException>(() => new Append(S12, version, [Up]));

    [Fact]
    public void Already_so_writes_nothing()
    {
        var accepted = new Accepted([], alreadySo: CounterCode.AlreadyZero);

        Assert.Empty(accepted.Writes);
        Assert.Equal(CounterCode.AlreadyZero, accepted.AlreadySo);
    }

    [Fact]
    public void Already_so_with_a_write_is_refused() =>
        Assert.Throws<ArgumentException>(() => new Accepted([new Append(S12, 7, [Up])], alreadySo: CounterCode.AlreadyZero));

    [Fact]
    public void A_copy_cannot_add_a_write_to_already_so()
    {
        var alreadySo = new Accepted([], alreadySo: CounterCode.AlreadyZero);

        Assert.Throws<ArgumentException>(() => alreadySo with { Writes = [new Append(S12, 7, [Up])] });
    }

    [Fact]
    public void A_part_is_quarantined_beside_a_write()
    {
        var accepted = new Accepted([new Append(S12, 7, [Up])], [new QuarantinedPart("items[4]", "seq after INCIDENT_CLOSED 12")]);

        var part = Assert.Single(accepted.QuarantinedParts);
        Assert.Equal("items[4]", part.Path);
    }

    [Theory]
    [InlineData("", "a reason")]
    [InlineData("items[4]", " ")]
    public void A_quarantined_part_has_a_path_and_a_reason(string path, string reason) =>
        Assert.Throws<ArgumentException>(() => new QuarantinedPart(path, reason));

    [Fact]
    public void A_refusal_has_a_code() => Assert.Throws<ArgumentNullException>(() => new Rejected(null!));

    [Fact]
    public void A_quarantine_has_a_reason() => Assert.Throws<ArgumentException>(() => new Quarantined(""));

    [Theory]
    [InlineData(InputKind.Command, true)]
    [InlineData(InputKind.Fact, false)]
    public void Only_a_command_is_refused(InputKind kind, bool accepts) =>
        Assert.Equal(accepts, new Rejected(CounterCode.Overflow).Accepts(kind));

    [Theory]
    [InlineData(InputKind.Command, false)]
    [InlineData(InputKind.Fact, true)]
    public void Only_a_fact_is_quarantined(InputKind kind, bool accepts) =>
        Assert.Equal(accepts, new Quarantined("incident number outside INCIDENT").Accepts(kind));

    [Theory]
    [InlineData(InputKind.Command)]
    [InlineData(InputKind.Fact)]
    public void Any_input_is_accepted(InputKind kind) => Assert.True(new Accepted([]).Accepts(kind));
}
