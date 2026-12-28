using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel;

namespace Ubisum.DeviceConnectivity;

/// <summary>
/// Decides a device's batch (HLD 4.6; Kernel spec 4.10): takes the items' numbers, so that an item sent again is known as
/// a repeat, and keeps the new lines of a FAULT_REPORT. What the other items say is not kept yet (plan row 1.24).
/// </summary>
public sealed class DeviceBatchDecider : IRowsDecider<DeviceState, LoadedBatch, DeviceEvent>
{
    public DeviceState Initial { get; } = new();

    /// <summary>A batch with nothing new, an empty one too, is accepted and changes nothing.</summary>
    public Decision<DeviceEvent> Decide(DeviceState state, Message input, DecisionContext<LoadedBatch> context)
    {
        var newItems = FindNewItems(context.Rows);
        if (newItems.Count == 0)
        {
            return Decision<DeviceEvent>.Accept();
        }

        var numbersTaken = TakeNumbers(context, newItems);
        return FindNewFaultLines(context, newItems)
            .Aggregate(numbersTaken, (decision, line) => decision.Insert(line));
    }

    /// <summary>No event exists yet.</summary>
    public DeviceState Evolve(DeviceState state, DeviceEvent e) =>
        state;

    /// <summary>The items never processed before; of two with one number, the first.</summary>
    private static List<Item> FindNewItems(LoadedBatch rows)
    {
        var seqs = rows.Batch.Items.Select(item => (long)item.Seq).ToArray();
        var newSeqs = ProcessedSeqs.FindNew(rows.Ranges?.Ranges ?? [], seqs);
        return rows.Batch.Items
            .IntersectBy(newSeqs, item => (long)item.Seq)
            .ToList();
    }

    private static Accepted<DeviceEvent> TakeNumbers(DecisionContext<LoadedBatch> context, List<Item> newItems)
    {
        var held = context.Rows.Ranges;
        var newSeqs = newItems.Select(item => (long)item.Seq).ToArray();
        var changed = new DeviceRanges(context.StreamId, ProcessedSeqs.BuildRanges(held?.Ranges ?? [], newSeqs));
        var decision = Decision<DeviceEvent>.Accept();
        return held is null
            ? decision.Insert(changed)
            : decision.Update(held, changed);
    }

    private static IReadOnlyList<FaultReportLine> FindNewFaultLines(
        DecisionContext<LoadedBatch> context,
        List<Item> newItems)
    {
        var received = newItems
            .Where(item => item.BodyCase == Item.BodyOneofCase.FaultReport)
            .SelectMany(item => FaultReportLines.FromReport(
                context.StreamId,
                context.ReceivedAt,
                item.FaultReport));
        return FaultReportLines.FindNew(context.Rows.HeldFaultLines, received);
    }
}
