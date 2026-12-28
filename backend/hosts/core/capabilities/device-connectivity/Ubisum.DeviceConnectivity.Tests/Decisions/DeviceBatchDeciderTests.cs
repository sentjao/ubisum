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

    private Accepted<DeviceEvent> Decide(DeviceRanges? held, params uint[] seqs) =>
        Decide(
            held,
            heldFaultLines: [],
            seqs.Select(seq => new Item { Seq = seq, Heartbeat = new StatusReport() }).ToArray());

    private Accepted<DeviceEvent> Decide(
        DeviceRanges? held,
        FaultLineKey[] heldFaultLines,
        params Item[] items)
    {
        var batch = new Batch { Items = { items } };
        var id = Ids.DeviceBatch(_device, 1);
        var input = new Message<string>(id, id, id, DateTimeOffset.UnixEpoch, new Actor.Device(_device), "the batch");
        var context = new DecisionContext<LoadedBatch>(
            input,
            _device,
            InputKind.Fact,
            Guid.NewGuid,
            new LoadedBatch(batch, held, heldFaultLines));

        var decision = _decider.Decide(_decider.Initial, input, context);

        return Assert.IsType<Accepted<DeviceEvent>>(decision);
    }
}
