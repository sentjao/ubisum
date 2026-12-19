using System.Text.Json;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>The enum converter's details (Kernel spec 6.2, items 1–5), through <see cref="WireJson.Options"/>.</summary>
public class TolerantEnumConverterTests
{
    [Theory]
    [InlineData(Reason.Unknown, "\"unknown\"")]
    [InlineData(Reason.Stolen, "\"stolen\"")]
    [InlineData(Reason.FalseAlarm, "\"falseAlarm\"")]
    [InlineData(Reason.LostAndFound, "\"lost-and-found\"")]
    public void A_member_is_written_camelCase_or_by_its_member_name(Reason reason, string json) =>
        Assert.Equal(json, JsonSerializer.Serialize(reason, WireJson.Options));

    [Theory]
    [InlineData("\"falseAlarm\"")]
    [InlineData("\"FalseAlarm\"")]
    [InlineData("\"falsealarm\"")]
    [InlineData("\"FALSEALARM\"")]
    public void A_name_is_read_in_any_case(string json) =>
        Assert.Equal(Reason.FalseAlarm, Read<Reason>(json));

    [Fact]
    public void A_member_name_is_read_back() =>
        Assert.Equal(Reason.LostAndFound, Read<Reason>("\"lost-and-found\""));

    [Theory]
    [InlineData("\"burgled\"")]
    [InlineData("\"lostAndFound\"")]
    [InlineData("\"1\"")]
    [InlineData("\"\"")]
    public void An_unknown_name_reads_as_Unknown(string json) =>
        Assert.Equal(Reason.Unknown, Read<Reason>(json));

    [Theory]
    [InlineData("1")]
    [InlineData("0")]
    [InlineData("42")]
    public void A_number_is_refused(string json) =>
        Assert.Throws<JsonException>(() => Read<Reason>(json));

    [Theory]
    [InlineData("true")]
    [InlineData("{}")]
    [InlineData("[]")]
    public void Another_token_is_refused(string json) =>
        Assert.Throws<JsonException>(() => Read<Reason>(json));

    [Fact]
    public void An_enum_without_Unknown_at_zero_refuses_an_unknown_name() =>
        Assert.Throws<JsonException>(() => Read<Phase>("\"sleeping\""));

    [Fact]
    public void An_enum_without_Unknown_at_zero_reads_its_own_names() =>
        Assert.Equal(Phase.Busy, Read<Phase>("\"busy\""));

    [Fact]
    public void An_undeclared_value_is_never_written() =>
        Assert.Throws<JsonException>(() => JsonSerializer.Serialize((Reason)42, WireJson.Options));

    [Fact]
    public void A_flags_enum_is_refused_at_its_first_use()
    {
        var error = Assert.Throws<NotSupportedException>(() =>
            JsonSerializer.Serialize(new WithRights { Rights = Rights.Read }, WireJson.Options));

        Assert.Contains("[Flags]", error.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void Two_names_differing_only_in_case_are_refused_at_first_use()
    {
        var error = Assert.Throws<NotSupportedException>(() => JsonSerializer.Serialize(Clash.Ok, WireJson.Options));

        Assert.Contains("\"ok\"", error.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void An_alias_is_refused_at_first_use()
    {
        var error = Assert.Throws<NotSupportedException>(() => JsonSerializer.Serialize(Alias.Current, WireJson.Options));

        Assert.Contains("two members with the value", error.Message, StringComparison.Ordinal);
    }

    [Theory]
    [InlineData("null", null)]
    [InlineData("\"stolen\"", Reason.Stolen)]
    [InlineData("\"burgled\"", Reason.Unknown)]
    public void A_nullable_enum_is_read_the_same_way(string json, Reason? expected) =>
        Assert.Equal(expected, Read<Reason?>(json));

    [Fact]
    public void A_dictionary_key_is_written_and_read_as_a_name()
    {
        var counts = new Dictionary<Reason, int> { [Reason.FalseAlarm] = 2 };

        var json = JsonSerializer.Serialize(counts, WireJson.Options);

        Assert.Equal("""{"falseAlarm":2}""", json);
        Assert.Equal(counts, Read<Dictionary<Reason, int>>(json));
    }

    private static T? Read<T>(string json) => JsonSerializer.Deserialize<T>(json, WireJson.Options);
}
