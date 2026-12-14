using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Tests;

/// <summary>A decision's code: the declared literal, never the member's name (Kernel spec 4.1).</summary>
public sealed class DecisionCodeTests
{
    private enum IncidentRefusal
    {
        [JsonStringEnumMemberName("GracePeriodOver")] GracePeriodIsOver = 1,
        [JsonStringEnumMemberName("NoOpenIncident")] NoOpenIncident = 2,
        Forgotten = 3,
    }

    private enum ConfigurationRefusal
    {
        [JsonStringEnumMemberName("NoOpenIncident")] NoOpenIncident = 1,
    }

    [Fact]
    public void The_literal_is_the_attributes_never_the_members_name() =>
        Assert.Equal("GracePeriodOver", DecisionCode.Of(IncidentRefusal.GracePeriodIsOver).Literal);

    [Fact]
    public void A_member_without_the_attribute_is_refused()
    {
        var refused = Assert.Throws<ArgumentException>(() => DecisionCode.Of(IncidentRefusal.Forgotten));

        Assert.Contains("IncidentRefusal.Forgotten", refused.Message);
    }

    [Fact]
    public void An_enum_that_is_not_a_code_enum_is_refused() =>
        Assert.Throws<ArgumentException>(() => DecisionCode.Of(DayOfWeek.Monday));

    [Fact]
    public void A_value_that_is_not_a_member_is_refused() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => DecisionCode.Of((IncidentRefusal)99));

    [Fact]
    public void A_code_is_its_member() => Assert.True(DecisionCode.Of(IncidentRefusal.NoOpenIncident).Is(IncidentRefusal.NoOpenIncident));

    [Fact]
    public void A_code_is_not_another_member() =>
        Assert.False(DecisionCode.Of(IncidentRefusal.NoOpenIncident).Is(IncidentRefusal.GracePeriodIsOver));

    [Fact]
    public void The_same_literal_of_two_enums_is_two_codes() =>
        Assert.NotEqual(DecisionCode.Of(IncidentRefusal.NoOpenIncident), DecisionCode.Of(ConfigurationRefusal.NoOpenIncident));

    [Fact]
    public void A_code_prints_as_its_literal() =>
        Assert.Equal("GracePeriodOver", DecisionCode.Of(IncidentRefusal.GracePeriodIsOver).ToString());
}
