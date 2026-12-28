using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.DeviceConnectivity;

/// <summary>
/// Decides a device's batch (HLD 4.6; Kernel spec 4.10): takes the items' numbers, so that an item sent again is known as
/// a repeat, keeps the new lines of a FAULT_REPORT, and puts the bad items in the quarantine beside the good ones. What
/// the other items say is not kept yet (plan row 1.24).
/// </summary>
public sealed class DeviceBatchDecider : IRowsDecider<DeviceState, LoadedBatch, DeviceEvent>
{
    public DeviceState Initial { get; } = new();

    /// <summary>A batch with nothing new, an empty one too, is accepted and changes nothing.</summary>
    public Decision<DeviceEvent> Decide(DeviceState state, Message input, DecisionContext<LoadedBatch> context)
    {
        var newItems = FindNewItems(context.Rows);
        var numbersTaken = TakeNumbers(context, newItems);
        var linesKept = FindNewFaultLines(context, newItems)
            .Aggregate(numbersTaken, (decision, line) => decision.Insert(line));
        return FindBadItems(context, input, newItems)
            .Aggregate(linesKept, (decision, badItem) => decision.Insert(badItem));
    }

    /// <summary>No event exists yet.</summary>
    public DeviceState Evolve(DeviceState state, DeviceEvent e) =>
        state;

    /// <summary>
    /// The items never processed before; of two with one number, the first. An item without a number is always new:
    /// nothing tells that it came before.
    /// </summary>
    private static List<ReceivedItem> FindNewItems(LoadedBatch rows)
    {
        var newSeqs = ProcessedSeqs.FindNew(rows.Ranges?.Ranges ?? [], SeqsOf(rows.Items));
        var withoutNumber = rows.Items.Where(received => received.Item.Seq == 0);
        return rows.Items
            .IntersectBy(newSeqs, received => received.Item.Seq)
            .Concat(withoutNumber)
            .ToList();
    }

    /// <summary>The bad items' numbers are taken too: sent again, they are repeats like any other.</summary>
    private static Accepted<DeviceEvent> TakeNumbers(
        DecisionContext<LoadedBatch> context,
        List<ReceivedItem> newItems)
    {
        var decision = Decision<DeviceEvent>.Accept();
        var newSeqs = SeqsOf(newItems);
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

    private static IReadOnlyList<FaultReportLine> FindNewFaultLines(
        DecisionContext<LoadedBatch> context,
        List<ReceivedItem> newItems)
    {
        var received = newItems
            .Where(received => received.QuarantineReason is null)
            .Select(received => received.Item)
            .Where(item => item.BodyCase == Item.BodyOneofCase.FaultReport)
            .SelectMany(item => FaultReportLines.FromReport(
                context.StreamId,
                context.ReceivedAt,
                item.FaultReport));
        return FaultReportLines.FindNew(context.Rows.HeldFaultLines, received);
    }

    private static IEnumerable<QuarantinedItem> FindBadItems(
        DecisionContext<LoadedBatch> context,
        Message input,
        List<ReceivedItem> newItems) =>
        newItems
            .Where(received => received.QuarantineReason is not null)
            .Select(received => new QuarantinedItem(
                context.StreamId,
                input.Id.Value,
                received.Index,
                received.Item.Seq == 0 ? null : received.Item.Seq,
                context.ReceivedAt,
                received.QuarantineReason!,
                received.Item.ForLog().ToString()));

    /// <summary>The numbers of the items that have one.</summary>
    private static long[] SeqsOf(IReadOnlyList<ReceivedItem> items) =>
        items
            .Select(received => (long)received.Item.Seq)
            .Where(seq => seq != 0)
            .ToArray();
}
