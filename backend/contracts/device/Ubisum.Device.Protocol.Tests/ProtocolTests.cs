using System.Text.Json;
using Google.Protobuf;
using Google.Protobuf.Reflection;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.Device.Protocol.Tests;

/// <summary>
/// The classes generated from the device protocol's .proto, on the payloads of the vectors shared with the firmware
/// (contracts/device/samples/protocol/v1/vectors).
/// </summary>
public class ProtocolTests
{
    public static TheoryData<string, string> Envelopes =>
        new()
        {
            { "batch-envelope.json", nameof(Batch) },
            { "reply-envelope.json", nameof(Reply) },
        };

    /// <summary>
    /// protobuf keeps a field it does not know and writes it back, which would hide a field missing in our classes, so
    /// here the unknown ones are dropped.
    /// </summary>
    [Theory]
    [MemberData(nameof(Envelopes))]
    public void APayloadIsReadAndWrittenBackByteForByte(string vector, string type)
    {
        var payload = PayloadOf(vector);

        var message = ParserOf(type).WithDiscardUnknownFields(true).ParseFrom(payload);

        Assert.Equal(payload, message.ToByteArray());
    }

    [Theory]
    [MemberData(nameof(Envelopes))]
    public void TheProbeReadsTheVersionOfAnyTopLevelMessage(string vector, string type)
    {
        var payload = PayloadOf(vector);

        var probe = VersionProbe.Parser.ParseFrom(payload);

        Assert.True(probe.HasV, type);
        Assert.Equal(1u, probe.V);
    }

    /// <summary>A rule the validator does not know would stop the Gateway's start (Kernel spec 6.9 item 4).</summary>
    [Fact]
    public void TheValidatorKnowsEveryRuleOfTheContract()
    {
        var refused = Record.Exception(NewValidator);

        Assert.Null(refused);
    }

    [Theory]
    [MemberData(nameof(Envelopes))]
    public void APayloadKeepsEveryBound(string vector, string type)
    {
        var message = ParserOf(type).ParseFrom(PayloadOf(vector));

        Assert.Empty(NewValidator().Validate(message));
    }

    /// <summary>
    /// Where the device is stays out of the logs only while the .proto marks these five fields <c>debug_redact</c>
    /// (Kernel spec 6.10). Nothing else fails when a mark is lost.
    /// </summary>
    [Fact]
    public void ALocationInALogHidesWhereTheDeviceIs()
    {
        var location = new Location
        {
            Gnss = new GnssFix { LatitudeE7 = 320853000, LongitudeE7 = 347818000, AccuracyM = 12 },
            Cells = new CellScan { Cells = { new Cell { Plmn = "42501", Tac = 777, CellId = 8888888 } } },
            Wifi = new WifiScan { AccessPoints = { new WifiAp { Bssid = Bssid(), RssiDbm = -60 } } },
        };

        Assert.Equal(
            """
            {"gnss":{"latitudeE7":"****","longitudeE7":"****","accuracyM":12},
            "cells":{"cells":[{"plmn":"42501","tac":"****","cellId":"****"}]},
            "wifi":{"accessPoints":[{"bssid":"****","rssiDbm":-60}]}}
            """.ReplaceLineEndings(""),
            location.ForLog().ToString());
    }

    private static ProtoSizeValidator NewValidator() =>
        new(Batch.Descriptor, Reply.Descriptor);

    private static ByteString Bssid() =>
        ByteString.CopyFrom(1, 2, 3, 4, 5, 6);

    private static MessageParser ParserOf(string type) =>
        ProtocolReflection.Descriptor.FindTypeByName<MessageDescriptor>(type).Parser;

    private static byte[] PayloadOf(string vector)
    {
        var path = Path.Combine(AppContext.BaseDirectory, "Vectors", vector);
        using var json = JsonDocument.Parse(File.ReadAllBytes(path));
        return Convert.FromHexString(json.RootElement.GetProperty("payload").GetString()!);
    }
}
