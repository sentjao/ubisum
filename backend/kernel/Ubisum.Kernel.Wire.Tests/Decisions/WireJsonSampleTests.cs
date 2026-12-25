using System.Text.Json;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// The golden sample of the one JSON configuration (Kernel spec 6.2, 1.4): a fixed message gives exactly the committed
/// line, and the committed line, read strictly, gives exactly that line again. A change of a default by a new .NET
/// fails here. The file is never edited; a new form gets a new file beside it.
/// </summary>
public class WireJsonSampleTests
{
    private static readonly SampleMessage _fixedMessage = new()
    {
        Id = Guid.Parse("11111111-1111-4111-8111-111111111111"),
        Text = "Shalom, שלום, привет <&> " + (char)0x202E,
        Missing = null,
        Count = 42,
        Big = 9_007_199_254_740_993,
        Amount = 12.50m,
        Flag = true,
        At = new DateTimeOffset(2026, 12, 4, 12, 0, 0, 123, TimeSpan.Zero),
        Reason = Reason.FalseAlarm,
        Renamed = Reason.LostAndFound,
        NoReason = null,
        Reasons = [Reason.Stolen, Reason.FalseAlarm],
        Nested = new SampleNested { Name = "inner", Reason = Reason.Stolen },
        Counts = new Dictionary<Reason, int> { [Reason.Stolen] = 2 },
    };

    [Fact]
    public void The_fixed_message_gives_exactly_the_committed_line() =>
        Assert.Equal(Sample(), JsonSerializer.Serialize(_fixedMessage, WireJson.Options));

    [Fact]
    public void The_committed_line_read_strictly_gives_it_again()
    {
        var read = JsonSerializer.Deserialize<SampleMessage>(Sample(), WireJson.StrictForSamples);

        Assert.Equal(Sample(), JsonSerializer.Serialize(read, WireJson.Options));
    }

    private static string Sample() =>
        File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Samples", "wirejson.v1.json")).TrimEnd('\r', '\n');
}
