using System.Text.Json.Nodes;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// The compile check of Kernel spec 1.4 item 4 for a message <c>Up</c> step: the shape 6.6 shows, written as an owner
/// would write it, compiles against <see cref="IUpStep{TContract}"/> and does what it says.
/// </summary>
public class UpStepTests
{
    [Fact]
    public void The_spec_s_step_duplicates_reason_as_closeReason()
    {
        var json = new JsonObject { ["reason"] = "Stolen" };

        new IncidentFacts_2_to_3().Up(json);

        Assert.Equal("Stolen", json["closeReason"]!.GetValue<string>());
        Assert.Equal("Stolen", json["reason"]!.GetValue<string>());
    }

    [Fact]
    public void The_spec_s_step_keeps_a_closeReason_already_there()
    {
        var json = new JsonObject { ["reason"] = "Stolen", ["closeReason"] = "Recovered" };

        new IncidentFacts_2_to_3().Up(json);

        Assert.Equal("Recovered", json["closeReason"]!.GetValue<string>());
    }

    [Fact]
    public void A_step_raises_the_form_it_names() =>
        Assert.Equal(2, ((IUpStep<IncidentFacts>)new IncidentFacts_2_to_3()).From);

    private sealed record IncidentFacts(string? Reason, string? CloseReason);

    private sealed class IncidentFacts_2_to_3 : IUpStep<IncidentFacts>
    {
        public int From => 2;

        public void Up(JsonObject json)
        {
            if (!json.ContainsKey("closeReason"))
                json["closeReason"] = json["reason"]?.DeepClone();
        }
    }
}
