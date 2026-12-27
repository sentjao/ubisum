using Ubisum.Kernel;

namespace Ubisum.DeviceConnectivity;

/// <summary>
/// Decides a device's batch (HLD 4.6; Kernel spec 4.10). So far it takes the items' numbers, so that an item sent again
/// is known as a repeat; what the items say is not kept yet (plan row 1.24).
/// </summary>
public sealed class DeviceBatchDecider : IRowsDecider<DeviceState, LoadedBatch, DeviceEvent>
{
    public DeviceState Initial { get; } = new();

    /// <summary>A batch with nothing new, an empty one too, is accepted and changes nothing.</summary>
    public Decision<DeviceEvent> Decide(DeviceState state, Message input, DecisionContext<LoadedBatch> context)
    {
        var (batch, held) = context.Rows;
        var seqs = batch.Items.Select(item => (long)item.Seq).ToArray();
        var ranges = held?.Ranges ?? [];
        var decision = Decision<DeviceEvent>.Accept();
        if (ProcessedSeqs.FindNew(ranges, seqs).Length == 0)
        {
            return decision;
        }

        var changed = new DeviceRanges(context.StreamId, ProcessedSeqs.BuildRanges(ranges, seqs));
        return held is null
            ? decision.Insert(changed)
            : decision.Update(held, changed);
    }

    /// <summary>No event exists yet.</summary>
    public DeviceState Evolve(DeviceState state, DeviceEvent e) =>
        state;
}
