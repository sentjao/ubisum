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

    private sealed record Range(int First, int Last);

    private sealed record Fault(string Code);

    private static readonly Guid _s12 = new("01935b6e-1c2d-7a00-8000-000000000012");
    private static readonly Guid _s13 = new("01935b6e-1c2d-7a00-8000-000000000013");

    [Fact]
    public void Appends_to_two_streams_in_one_decision()
    {
        var accepted = Decision<CounterEvent>.Accept()
            .Append(_s12, new Reset())
            .Append(_s13, new CountedUp(1), new CountedUp(2));

        Assert.Equal([_s12, _s13], accepted.Appends.Select(w => w.StreamId));
        Assert.Equal([new Reset()], accepted.Appends[0].Events);
        Assert.Equal(2, accepted.Appends[1].Events.Count);
        Assert.Empty(accepted.QuarantinedParts);
        Assert.Null(accepted.AlreadySoCode);
    }

    [Fact]
    public void Each_step_is_a_new_decision()
    {
        var empty = Decision<CounterEvent>.Accept();

        _ = empty.Append(_s12, new Reset());

        Assert.Empty(empty.Appends);
    }

    [Fact]
    public void Two_writes_to_one_stream_are_refused() =>
        Assert.Throws<InvalidOperationException>(() =>
            Decision<CounterEvent>.Accept().Append(_s12, new Reset()).Append(_s12, new Reset()));

    [Fact]
    public void A_write_without_events_is_refused() =>
        Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Accept().Append(_s12));

    [Fact]
    public void A_write_to_the_empty_stream_is_refused() =>
        Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Accept().Append(Guid.Empty, new Reset()));

    [Fact]
    public void Already_so_writes_nothing()
    {
        var accepted = Decision<CounterEvent>.AlreadySo(CounterCode.AlreadyZero);

        Assert.Empty(accepted.Appends);
        Assert.Equal(DecisionCode.Of(CounterCode.AlreadyZero), accepted.AlreadySoCode);
    }

    [Fact]
    public void A_write_after_already_so_is_refused() =>
        Assert.Throws<InvalidOperationException>(() =>
            Decision<CounterEvent>.AlreadySo(CounterCode.AlreadyZero).Append(_s12, new Reset()));

    [Fact]
    public void A_part_is_quarantined_beside_a_write()
    {
        var accepted = Decision<CounterEvent>.Accept()
            .Append(_s12, new Reset())
            .QuarantinePart("items[4]", "seq after INCIDENT_CLOSED 12");

        var part = Assert.Single(accepted.QuarantinedParts);
        Assert.Equal("items[4]", part.Path);
        Assert.Single(accepted.Appends);
    }

    [Fact]
    public void Rows_of_different_tables_are_changed_in_one_list_in_the_order_given()
    {
        var writer = new ListingWriter();

        var accepted = Decision<CounterEvent>.Accept()
            .Update(new Range(1, 5), new Range(1, 9))
            .Insert(new Fault("E7"));
        accepted.RowChanges.ToList().ForEach(change => change.WriteTo(writer));

        Assert.Equal(
            [
                "update Range { First = 1, Last = 5 } to Range { First = 1, Last = 9 }",
                "insert Fault { Code = E7 }",
            ],
            writer.Written);
    }

    [Fact]
    public void Each_step_keeps_what_the_others_added()
    {
        var accepted = Decision<CounterEvent>.Accept()
            .Insert(new Fault("E7"))
            .Append(_s12, new Reset())
            .QuarantinePart("items[4]", "seq after INCIDENT_CLOSED 12")
            .Insert(new Fault("E8"));

        Assert.Equal(2, accepted.RowChanges.Count);
        Assert.Single(accepted.Appends);
        Assert.Single(accepted.QuarantinedParts);
    }

    [Fact]
    public void A_row_change_after_already_so_is_refused()
    {
        var alreadySo = Decision<CounterEvent>.AlreadySo(CounterCode.AlreadyZero);

        Assert.Throws<InvalidOperationException>(() => alreadySo.Insert(new Fault("E7")));
        Assert.Throws<InvalidOperationException>(() => alreadySo.Update(new Fault("E7"), new Fault("E8")));
    }

    [Theory]
    [InlineData("", "a reason")]
    [InlineData("items[4]", " ")]
    public void A_quarantined_part_has_a_path_and_a_reason(string path, string reason) =>
        Assert.Throws<ArgumentException>(() => Decision<CounterEvent>.Accept().QuarantinePart(path, reason));

    [Fact]
    public void A_refusal_carries_its_code() =>
        Assert.True(Decision<CounterEvent>.Reject(CounterCode.Overflow).Code.Is(CounterCode.Overflow));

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

    /// <summary>The runner's side, as text.</summary>
    private sealed class ListingWriter : IRowChangeWriter
    {
        public List<string> Written { get; } = [];

        public void Insert<TRow>(TRow row)
            where TRow : notnull =>
            Written.Add($"insert {row}");

        public void Update<TRow>(TRow read, TRow changed)
            where TRow : notnull =>
            Written.Add($"update {read} to {changed}");
    }
}
