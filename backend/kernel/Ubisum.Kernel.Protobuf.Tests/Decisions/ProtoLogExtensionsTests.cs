using Google.Protobuf;

namespace Ubisum.Kernel.Protobuf.Tests;

/// <summary>A protobuf message as a log may show it (Kernel spec 6.10).</summary>
public class ProtoLogExtensionsTests
{
    [Fact]
    public void EveryMarkedValueIsHiddenAtAnyDepthAndTheRestStays()
    {
        var sighting = new Sighting
        {
            Note = "seen",
            Fix = new Fix { LatitudeE7 = 320853000, LongitudeE7 = 347818000, AccuracyM = 12 },
            Scans =
            {
                new Scan { Cells = { new Cell { Plmn = "42501", Tac = 777, CellId = 8888888 } } },
                new Scan { AccessPoints = { AccessPoint(-60), AccessPoint(-71) } },
            },
        };

        Assert.Equal(
            """
            {"note":"seen",
            "fix":{"latitudeE7":"****","longitudeE7":"****","accuracyM":12},
            "scans":[
            {"cells":[{"plmn":"42501","tac":"****","cellId":"****"}]},
            {"accessPoints":[{"bssid":"****","rssiDbm":-60},{"bssid":"****","rssiDbm":-71}]}]}
            """.ReplaceLineEndings(""),
            sighting.ForLog().ToString());
    }

    public static TheoryData<Sighting, string> MarkedOnTheFieldItself =>
        new()
        {
            { new Sighting { Secret = "abc" }, """{"secret":"****"}""" },
            { new Sighting { SecretNames = { "abc", "def" } }, """{"secretNames":"****"}""" },
            {
                new Sighting { SecretFix = new Fix { AccuracyM = 12 } },
                """{"secretFix":"****"}"""
            },
        };

    [Theory]
    [MemberData(nameof(MarkedOnTheFieldItself))]
    public void AMarkedOneofListOrMessageIsHiddenWhole(Sighting sighting, string expected)
    {
        Assert.Equal(expected, sighting.ForLog().ToString());
    }

    [Fact]
    public void AMarkedZeroIsHiddenAndAFieldNotSetIsNotShown()
    {
        Assert.Equal(
            """{"latitudeE7":"****"}""",
            new Fix { LatitudeE7 = 0 }.ForLog().ToString());
    }

    [Fact]
    public void ATextStaysReadableOnOneLine()
    {
        Assert.Equal(
            """{"note":"\"да\" <b>\n"}""",
            new Sighting { Note = "\"да\" <b>\n" }.ForLog().ToString());
    }

    [Fact]
    public void TheMessageItselfIsNotChanged()
    {
        var fix = new Fix { LatitudeE7 = 320853000 };

        _ = fix.ForLog().ToString();

        Assert.Equal(320853000, fix.LatitudeE7);
    }

    [Fact]
    public void TheJsonIsMadeOnceWhenFirstAsked()
    {
        var fix = new Fix { AccuracyM = 1 };
        var forLog = fix.ForLog();

        fix.AccuracyM = 2;
        var first = forLog.ToString();
        fix.AccuracyM = 3;

        Assert.Equal("""{"accuracyM":2}""", first);
        Assert.Same(first, forLog.ToString());
    }

    [Fact]
    public void AMessageNotSetGivesNull()
    {
        Assert.Null(new Sighting().Fix.ForLog());
    }

    private static AccessPoint AccessPoint(int rssiDbm) =>
        new() { Bssid = ByteString.CopyFrom(1, 2, 3, 4, 5, 6), RssiDbm = rssiDbm };
}
