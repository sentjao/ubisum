using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.DeviceConnectivity;

/// <summary>
/// Decides a device's batch (HLD 4.6; Kernel spec 4.10): takes the items' numbers, so that an item sent again is known as
/// a repeat, keeps the new lines of a FAULT_REPORT, and puts in the quarantine the bad items and a report with bad parts.
/// What the other items say is not kept yet (plan row 1.24).
/// </summary>
public sealed class DeviceBatchDecider : IRowsDecider<DeviceState, LoadedBatch, DeviceEvent>
{
    public DeviceState Initial { get; } = new();

    /// <summary>A batch with nothing new, an empty one too, is accepted and changes nothing.</summary>
    public Decision<DeviceEvent> Decide(DeviceState state, Message input, DecisionContext<LoadedBatch> context)
    {
        var newSeqs = ProcessedSeqs.FindNew(context.Rows.Ranges?.Ranges ?? [], SeqsOf(context.Rows.Items));
        var numbersTaken = TakeNumbers(context, newSeqs);
        var linesKept = FindNewFaultLines(context)
            .Aggregate(numbersTaken, (decision, line) => decision.Insert(line));
        return FindItemsToProcess(context.Rows.Items, newSeqs)
            .Where(received => received.Faults is not null)
            .Select(received => Quarantine(context, input, received))
            .Aggregate(linesKept, (decision, quarantined) => decision.Insert(quarantined));
    }

    /// <summary>No event exists yet.</summary>
    public DeviceState Evolve(DeviceState state, DeviceEvent e) =>
        state;

    /// <summary>
    /// The items never processed before; of two with one number, the first. An item without a number is always new:
    /// nothing tells that it came before. So is a FAULT_REPORT, whatever its number: a report is built with its batch,
    /// and may say what no earlier one did (HLD 6.6).
    /// </summary>
    private static IEnumerable<ReceivedItem> FindItemsToProcess(IReadOnlyList<ReceivedItem> items, long[] newSeqs)
    {
        var faultReports = items.Where(received => received.IsFaultReport);
        var others = items
            .Where(received => !received.IsFaultReport)
            .ToList();
        var withoutNumber = others.Where(received => received.Item.Seq == 0);
        return others
            .IntersectBy(newSeqs, received => received.Item.Seq)
            .Concat(withoutNumber)
            .Concat(faultReports);
    }

    /// <summary>The bad items' numbers are taken too: sent again, they are repeats like any other.</summary>
    private static Accepted<DeviceEvent> TakeNumbers(DecisionContext<LoadedBatch> context, long[] newSeqs)
    {
        var decision = Decision<DeviceEvent>.Accept();
        if (newSeqs.Length == 0)
        {
            return decision;
        }

        var held = context.Rows.Ranges;
        var changed = new DeviceRanges(context.StreamId, ProcessedSeqs.BuildRanges(held?.Ranges ?? [], newSeqs));
        return held is null
            ? decision.Insert(changed)
            : decision.Update(held, changed);
    }

    /// <summary>
    /// The lines of the batch's good FAULT_REPORT that are not held yet, whatever the item's number. A second good report
    /// is a bug of ours, and throws: <c>BatchReader</c> quarantines all of several.
    /// </summary>
    private static IReadOnlyList<FaultReportLine> FindNewFaultLines(DecisionContext<LoadedBatch> context)
    {
        var report = context.Rows.Items
            .Select(received => received.GoodFaultReport)
            .SingleOrDefault(report => report is not null);
        if (report is null)
        {
            return [];
        }

        var received = FaultReportLines.FromReport(context.StreamId, context.ReceivedAt, report);
        return FaultReportLines.FindNew(context.Rows.HeldFaultLines, received);
    }

    /// <summary>The item's row in the quarantine: as it came, with the parts left out of a good one.</summary>
    private static QuarantinedItem Quarantine(
        DecisionContext<LoadedBatch> context,
        Message input,
        ReceivedItem received) =>
        new(
            context.StreamId,
            input.Id.Value,
            received.Index,
            received.Item.Seq == 0 ? null : received.Item.Seq,
            context.ReceivedAt,
            received.Faults!,
            received.ItemAsItCame.ForLog().ToString());

    /// <summary>The numbers of the items that have one.</summary>
    private static long[] SeqsOf(IReadOnlyList<ReceivedItem> items) =>
        items
            .Select(received => (long)received.Item.Seq)
            .Where(seq => seq != 0)
            .ToArray();
}
