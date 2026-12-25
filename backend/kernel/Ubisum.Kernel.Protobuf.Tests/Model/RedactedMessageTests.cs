using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Protobuf.Tests;

/// <summary>A cleaned message in a usual log line (Kernel spec 6.10 item 2).</summary>
public class RedactedMessageTests
{
    [Fact]
    public void TheLinesTextAndItsAttributeHoldTheSameSafeJson()
    {
        var log = new ListLogger();

        log.RejectedWarn("D-1", new Fix { LatitudeE7 = 320853000, AccuracyM = 12 }.ForLog());

        const string safeJson = """{"latitudeE7":"****","accuracyM":12}""";
        var line = Assert.Single(log.Lines);
        Assert.Equal($"Rejected from D-1: {safeJson}", line.Text);
        Assert.Equal(safeJson, line.Attributes["Position"]?.ToString());
    }

    [Fact]
    public void AMessageNotSetDoesNotFailTheLine()
    {
        var log = new ListLogger();

        log.RejectedWarn("D-1", new Sighting().Fix.ForLog());

        Assert.Equal("Rejected from D-1: (null)", Assert.Single(log.Lines).Text);
    }
}

internal static partial class TestLog
{
    [LoggerMessage(1, LogLevel.Warning, "Rejected from {DeviceId}: {Position}")]
    public static partial void RejectedWarn(
        this ILogger log,
        string deviceId,
        RedactedMessage? position);
}
