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

    private Accepted<DeviceEvent> Decide(DeviceRanges? held, params uint[] seqs)
    {
        var batch = new Batch { Items = { seqs.Select(seq => new Item { Seq = seq, Heartbeat = new StatusReport() }) } };
        var id = Ids.DeviceBatch(_device, 1);
        var input = new Message<string>(id, id, id, DateTimeOffset.UnixEpoch, new Actor.Device(_device), "the batch");
        var context = new DecisionContext<LoadedBatch>(
            input,
            _device,
            InputKind.Fact,
            Guid.NewGuid,
            new LoadedBatch(batch, held));

        var decision = _decider.Decide(_decider.Initial, input, context);

        return Assert.IsType<Accepted<DeviceEvent>>(decision);
    }
}
