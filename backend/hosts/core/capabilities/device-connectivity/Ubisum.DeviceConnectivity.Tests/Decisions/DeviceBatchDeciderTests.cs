using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel;
using Ubisum.Kernel.Wire;

namespace Ubisum.DeviceConnectivity.Tests;

public sealed class DeviceBatchDeciderTests
{
    private static readonly Guid _device = Guid.Parse("0f8fad5b-d9cb-469f-a165-70867728950e");

    private readonly DeviceBatchDecider _decider = new();

    [Fact]
    public void The_first_items_of_a_device_insert_its_row()
    {
        var decision = Decide(held: null, 1, 2, 5);

        var insert = Assert.IsType<RowInsert<DeviceRanges>>(Assert.Single(decision.RowChanges));
        Assert.Equal(_device, insert.Row.DeviceId);
        Assert.Equal([1, 2, 5, 5], insert.Row.Ranges);
    }

    [Fact]
    public void New_items_update_the_row_as_it_was_read()
    {
        var held = new DeviceRanges(_device, [1, 5]);

        var decision = Decide(held, 5, 6);

        var update = Assert.IsType<RowUpdate<DeviceRanges>>(Assert.Single(decision.RowChanges));
        Assert.Same(held, update.Read);
        Assert.Equal(_device, update.Changed.DeviceId);
        Assert.Equal([1, 6], update.Changed.Ranges);
    }

    [Theory]
    [InlineData]
    [InlineData(2u, 3u)]
    public void A_batch_with_nothing_new_changes_nothing(params uint[] seqs) =>
        Assert.Empty(Decide(new DeviceRanges(_device, [1, 5]), seqs).RowChanges);

    [Fact]
    public void An_empty_batch_of_a_new_device_inserts_no_row() =>
        Assert.Empty(Decide(held: null).RowChanges);

    [Fact]
    public void The_new_lines_of_a_fault_report_are_inserted_beside_the_items_number()
    {
        var decision = Decide(
            new DeviceRanges(_device, [1, 5]),
            [new FaultLineKey(7, 1)],
            FaultReport(seq: 6, faultIds: [1, 2]));

        Assert.Equal(2, decision.RowChanges.Count);
        Assert.IsType<RowUpdate<DeviceRanges>>(decision.RowChanges[0]);
        var line = Assert.Single(InsertedLines(decision));
        Assert.Equal((_device, new FaultLineKey(7, 2)), (line.DeviceId, line.Key));
        Assert.Equal(DateTimeOffset.UnixEpoch, line.ReceivedAt);
    }

    /// <summary>A resend comes under a new number, and that number is taken.</summary>
    [Fact]
    public void A_fault_report_with_only_held_lines_takes_its_number_and_no_line()
    {
        var decision = Decide(
            new DeviceRanges(_device, [1, 5]),
            [new FaultLineKey(7, 1)],
            FaultReport(seq: 6, faultIds: [1]));

        Assert.IsType<RowUpdate<DeviceRanges>>(Assert.Single(decision.RowChanges));
    }

    [Fact]
    public void Of_two_items_with_one_number_only_the_first_is_taken()
    {
        var decision = Decide(
            held: null,
            heldFaultLines: [],
            FaultReport(seq: 1, faultIds: [1]),
            FaultReport(seq: 1, faultIds: [2]));

        Assert.Equal(new FaultLineKey(7, 1), Assert.Single(InsertedLines(decision)).Key);
    }

    [Fact]
    public void An_item_processed_before_adds_no_line()
    {
        var decision = Decide(
            new DeviceRanges(_device, [1, 5]),
            heldFaultLines: [],
            FaultReport(seq: 5, faultIds: [1]));

        Assert.Empty(decision.RowChanges);
    }

    [Fact]
    public void A_bad_item_is_quarantined_beside_the_good_ones()
    {
        var bad = new ReceivedItem(
            Index: 1,
            new Item
            {
                Seq = 7,
                Position = new Location { Gnss = new GnssFix { LatitudeE7 = 320_853_000, AccuracyM = 12 } },
            },
            "incident_id: missing in an incident");

        var decision = DecideReceived(new DeviceRanges(_device, [1, 5]), Good(0, FaultReport(seq: 6, faultIds: [1])), bad);

        Assert.Equal(3, decision.RowChanges.Count);
        var numbers = Assert.IsType<RowUpdate<DeviceRanges>>(decision.RowChanges[0]);
        Assert.Equal([1, 7], numbers.Changed.Ranges);
        Assert.Single(InsertedLines(decision));
        Assert.Equal(
            new QuarantinedItem(
                _device,
                Ids.DeviceBatch(_device, 1).Value,
                ItemIndex: 1,
                Seq: 7,
                DateTimeOffset.UnixEpoch,
                "incident_id: missing in an incident",
                """{"seq":7,"position":{"gnss":{"latitudeE7":"****","accuracyM":12}}}"""),
            Assert.Single(QuarantinedItems(decision)));
    }

    /// <summary>What a bad report says is not trusted, its lines neither.</summary>
    [Fact]
    public void A_bad_fault_report_adds_no_line()
    {
        var bad = new ReceivedItem(0, FaultReport(seq: 6, faultIds: [1]), "bad");

        Assert.Empty(InsertedLines(DecideReceived(held: null, bad)));
    }

    [Fact]
    public void A_bad_item_processed_before_is_not_quarantined_again()
    {
        var bad = new ReceivedItem(0, new Item { Seq = 5 }, "bad");

        Assert.Empty(DecideReceived(new DeviceRanges(_device, [1, 5]), bad).RowChanges);
    }

    /// <summary>Several such items in one batch are all kept, and none takes a number.</summary>
    [Fact]
    public void Items_without_a_number_are_quarantined_and_take_none()
    {
        var decision = DecideReceived(
            held: null,
            new ReceivedItem(0, new Item(), "bad"),
            new ReceivedItem(1, new Item { Seq = 0 }, "bad"));

        Assert.Equal(2, decision.RowChanges.Count);
        Assert.Equal([0, 1], QuarantinedItems(decision).Select(row => row.ItemIndex));
        Assert.All(QuarantinedItems(decision), row => Assert.Null(row.Seq));
    }

    /// <summary>The row's content is text: <c>jsonb</c> would refuse this character, and the batch with it.</summary>
    [Fact]
    public void The_character_0_is_escaped_in_the_quarantine()
    {
        var report = new FaultReport { FwVersion = "1.0\0" };
        var bad = new ReceivedItem(0, new Item { Seq = 1, FaultReport = report }, "bad");

        var row = Assert.Single(QuarantinedItems(DecideReceived(held: null, bad)));

        Assert.DoesNotContain('\0', row.Content);
        Assert.Contains("""1.0\u0000""", row.Content, StringComparison.Ordinal);
    }

    private static Item FaultReport(uint seq, uint[] faultIds) =>
        new()
        {
            Seq = seq,
            FaultReport = new FaultReport
            {
                RecordId = 7,
                Rows = { faultIds.Select(id => new FaultRow { FaultId = id }) },
            },
        };

    private static IEnumerable<FaultReportLine> InsertedLines(Accepted<DeviceEvent> decision) =>
        decision.RowChanges
            .OfType<RowInsert<FaultReportLine>>()
            .Select(insert => insert.Row);

    private static IEnumerable<QuarantinedItem> QuarantinedItems(Accepted<DeviceEvent> decision) =>
        decision.RowChanges
            .OfType<RowInsert<QuarantinedItem>>()
            .Select(insert => insert.Row);

    private static ReceivedItem Good(int index, Item item) =>
        new(index, item, QuarantineReason: null);

    private Accepted<DeviceEvent> Decide(DeviceRanges? held, params uint[] seqs) =>
        Decide(
            held,
            heldFaultLines: [],
            seqs.Select(seq => new Item { Seq = seq, Heartbeat = new StatusReport() }).ToArray());

    private Accepted<DeviceEvent> Decide(
        DeviceRanges? held,
        FaultLineKey[] heldFaultLines,
        params Item[] items) =>
        Decide(new LoadedBatch(items.Select((item, index) => Good(index, item)).ToList(), held, heldFaultLines));

    private Accepted<DeviceEvent> DecideReceived(DeviceRanges? held, params ReceivedItem[] items) =>
        Decide(new LoadedBatch(items, held, HeldFaultLines: []));

    private Accepted<DeviceEvent> Decide(LoadedBatch loaded)
    {
        var id = Ids.DeviceBatch(_device, 1);
        var input = new Message<string>(id, id, id, DateTimeOffset.UnixEpoch, new Actor.Device(_device), "the batch");
        var context = new DecisionContext<LoadedBatch>(
            input,
            _device,
            InputKind.Fact,
            Guid.NewGuid,
            loaded);

        var decision = _decider.Decide(_decider.Initial, input, context);

        return Assert.IsType<Accepted<DeviceEvent>>(decision);
    }
}
