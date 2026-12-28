using System.Security.Cryptography;
using System.Security.Cryptography.Cose;
using Google.Protobuf;
using Ubisum.Device.Protocol.V1;
using Ubisum.DeviceConnectivity.Infrastructure;

namespace Ubisum.DeviceConnectivity.Tests;

public sealed class BatchReaderTests
{
    private static readonly ECDsa _key = ECDsa.Create(ECCurve.NamedCurves.nistP256);

    private readonly BatchReader _batchReader = new();

    [Fact]
    public void Good_items_are_read_in_their_order()
    {
        var first = new Item { Seq = 7, Heartbeat = new StatusReport() };
        var second = new Item { Seq = 3, Hello = new Hello() };

        var items = Read(first, second);

        Assert.Equal([new ReceivedItem(0, first, null), new ReceivedItem(1, second, null)], items);
    }

    [Fact]
    public void An_empty_batch_has_no_items() =>
        Assert.Empty(Read());

    /// <summary>A field a later version of the protocol adds to the header is passed over, whatever its form.</summary>
    [Fact]
    public void The_header_is_passed_over()
    {
        var batch = new Batch
        {
            V = 1,
            DeviceId = ByteString.CopyFrom(new byte[16]),
            ReplyFaults = new ReplyFaults { Count = 0 },
            Items = { new Item { Seq = 1, Heartbeat = new StatusReport() } },
        };
        byte[] unknownField = [0xA2, 0x06, 0x01, 0x00];

        var items = _batchReader.ReadItems(Sign([.. batch.ToByteArray(), .. unknownField]));

        Assert.Null(Assert.Single(items).QuarantineReason);
    }

    /// <summary>One device's bug must not stop its good items, nor make the batch come again without end.</summary>
    [Fact]
    public void An_item_that_cannot_be_read_does_not_sink_the_others()
    {
        // seq = 5, then a heartbeat that says it is 100 bytes long and has only one.
        byte[] broken = [0x08, 0x05, 0x5A, 0x64, 0x00];
        var good = new Item { Seq = 6, Heartbeat = new StatusReport() };

        var items = ReadBytes(ByteString.CopyFrom(broken), good.ToByteString());

        Assert.StartsWith("unreadable: ", items[0].QuarantineReason, StringComparison.Ordinal);
        Assert.Equal(new Item { Seq = 5 }, items[0].Item);
        Assert.Equal(new ReceivedItem(1, good, null), items[1]);
    }

    /// <summary>Protobuf's strings are UTF-8; other bytes are the same fault as a broken length.</summary>
    [Fact]
    public void A_string_that_is_not_UTF8_makes_its_item_unreadable()
    {
        byte[] fwVersionOfOneBadByte = [0x4A, 0x01, 0xFF];
        byte[] item = [0x08, 0x05, 0xAA, 0x01, 0x03, .. fwVersionOfOneBadByte];

        var received = Assert.Single(ReadBytes(ByteString.CopyFrom(item)));

        Assert.StartsWith("unreadable: ", received.QuarantineReason, StringComparison.Ordinal);
        Assert.Equal(5u, received.Item.Seq);
    }

    /// <summary>The number is a type of a later protocol, or of nobody: the parser keeps it as an unknown field.</summary>
    [Fact]
    public void A_type_the_protocol_does_not_have_is_quarantined()
    {
        byte[] item = [0x08, 0x05, 0xFA, 0x01, 0x00];

        var received = Assert.Single(ReadBytes(ByteString.CopyFrom(item)));

        Assert.Equal("body: missing, or of a type the protocol does not have", received.QuarantineReason);
    }

    public static TheoryData<Item, string> BadItems =>
        new()
        {
            { Heartbeat(item => item.ClearSeq()), "seq: missing or 0" },
            { Heartbeat(item => item.Seq = 0), "seq: missing or 0" },
            { Heartbeat(item => item.ClearBody()), "body: missing, or of a type the protocol does not have" },
            { Heartbeat(item => item.IncidentId = 0), "incident_id: 0, or above the item's own seq" },
            { InIncident(item => item.IncidentId = 11), "incident_id: 0, or above the item's own seq" },
            { InIncident(item => item.ClearIncidentId()), "incident_id: missing in an incident" },
            { Heartbeat(item => item.IncidentId = 4), "incident_id: set outside an incident" },
            {
                new Item { Seq = 10, Hello = new Hello { Report = new StatusReport { State = MachineState.Incident } } },
                "incident_id: missing in an incident"
            },
            { new Item { Seq = 10, IncidentStart = new IncidentStart() }, "incident_id: missing in an incident" },
            { new Item { Seq = 10, IncidentClosed = new IncidentClosed() }, "incident_id: missing in an incident" },
            { new Item { Seq = 10, Position = new Location() }, "incident_id: missing in an incident" },
            { new Item { Seq = 10, Tamper = new Tamper() }, "incident_id: missing in an incident" },
            {
                new Item { Seq = 10, FaultReport = new FaultReport { FwVersion = new string('1', 33) } },
                "fault_report.fw_version: string.max_bytes = 32"
            },
        };

    [Theory]
    [MemberData(nameof(BadItems))]
    public void An_item_that_breaks_a_rule_is_quarantined_with_the_field_named(Item item, string reason) =>
        Assert.Contains(reason, Assert.Single(Read(item)).QuarantineReason, StringComparison.Ordinal);

    [Fact]
    public void Every_broken_rule_is_named() =>
        Assert.Equal(
            "seq: missing or 0; body: missing, or of a type the protocol does not have",
            Assert.Single(Read(new Item())).QuarantineReason);

    public static TheoryData<Item> GoodItems =>
        new()
        {
            Heartbeat(_ => { }),
            InIncident(_ => { }),
            InIncident(item => item.IncidentId = item.Seq),
            // A state this version does not know, or none, says nothing of an incident.
            Heartbeat(item => item.Heartbeat.ClearState()),
            new Item { Seq = 10, IncidentId = 4, Heartbeat = new StatusReport() },
            // By the state after the command, which the item does not name.
            new Item { Seq = 10, Ack = new CommandAck() },
            new Item { Seq = 10, IncidentId = 4, Nack = new CommandNack() },
            // Never set by the device, and read by nobody.
            new Item
            {
                Seq = 10,
                IncidentId = 4,
                FaultReport = new FaultReport { RecordId = 7, Degraded = new DegradedServices { FaultId = 1 } },
            },
        };

    [Theory]
    [MemberData(nameof(GoodItems))]
    public void An_item_that_keeps_the_rules_is_good(Item item) =>
        Assert.Null(Assert.Single(Read(item)).QuarantineReason);

    /// <summary>The bounds and the header are checked first, the report's own parts after them.</summary>
    [Fact]
    public void A_fault_report_is_read_without_its_bad_parts()
    {
        var goodRow = new FaultRow { FaultId = 1, Kind = FaultKind.PanicReset, Count = 1 };
        var report = new FaultReport { RecordId = 7, Rows = { new FaultRow(), goodRow } };

        var received = Assert.Single(Read(new Item { Seq = 10, FaultReport = report }));

        Assert.Null(received.QuarantineReason);
        Assert.StartsWith("fault_report.rows[0].fault_id: ", received.LeftOut?.Reason, StringComparison.Ordinal);
        Assert.Equal([goodRow], received.Item.FaultReport.Rows);
    }

    /// <summary>A reply names the lines of one fault record: of several none is chosen, the only good one neither.</summary>
    [Fact]
    public void Of_several_fault_reports_all_are_quarantined_as_they_came_and_the_other_items_read()
    {
        var goodRow = new FaultRow { FaultId = 1, Kind = FaultKind.PanicReset, Count = 1 };
        var good = new Item { Seq = 1, FaultReport = new FaultReport { RecordId = 7, Rows = { goodRow } } };
        var withBadRow = new Item
        {
            Seq = 2,
            FaultReport = new FaultReport { RecordId = 7, Rows = { goodRow, new FaultRow { FaultId = 2, Count = 1 } } },
        };
        var heartbeat = Heartbeat(_ => { });
        var bad = new Item { Seq = 3, FaultReport = new FaultReport { Rows = { goodRow } } };

        var items = Read(good, withBadRow, heartbeat, bad);

        const string several = "more than one FAULT_REPORT in the batch";
        Assert.Equal(
            [
                new ReceivedItem(0, good, several),
                new ReceivedItem(1, withBadRow, $"{several}; fault_report.rows[1].kind: missing"),
                new ReceivedItem(2, heartbeat, null),
                new ReceivedItem(3, bad, $"{several}; fault_report.record_id: missing or 0"),
            ],
            items);
    }

    private static Item Heartbeat(Action<Item> change) =>
        Changed(new Item { Seq = 10, Heartbeat = new StatusReport { State = MachineState.Guard } }, change);

    private static Item InIncident(Action<Item> change) =>
        Changed(
            new Item { Seq = 10, IncidentId = 4, Heartbeat = new StatusReport { State = MachineState.Incident } },
            change);

    private static Item Changed(Item item, Action<Item> change)
    {
        change(item);
        return item;
    }

    private static byte[] Sign(byte[] payload) =>
        CoseSign1Message.SignEmbedded(payload, new CoseSigner(_key, HashAlgorithmName.SHA256));

    private IReadOnlyList<ReceivedItem> Read(params Item[] items) =>
        _batchReader.ReadItems(Sign(new Batch { V = 1, Items = { items } }.ToByteArray()));

    /// <summary>The items' own bytes, each after the batch's tag for an item and its length.</summary>
    private IReadOnlyList<ReceivedItem> ReadBytes(params ByteString[] items) =>
        _batchReader.ReadItems(Sign(
            [.. items.SelectMany(item => new byte[] { 0x4A, (byte)item.Length }.Concat(item))]));
}
