using Google.Protobuf;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Reads a signed batch (HLD 6.3, stages 5 and 7): each item is read and checked by itself, so that a bad one never sinks
/// the good ones beside it. One rule is the batch's: at most one FAULT_REPORT in it. Pure. The constructor throws if the
/// .proto holds a bound that nobody checks.
/// </summary>
internal sealed class BatchReader
{
    private const string _severalFaultReports = "more than one FAULT_REPORT in the batch";

    private readonly FaultReportCheck _faultReportCheck = new();

    private readonly ItemValidator _itemValidator = new();

    private readonly ProtoSizeValidator _sizeValidator = new(Item.Descriptor);

    /// <summary>The batch's items in its order; at most one of them is a good FAULT_REPORT.</summary>
    public IReadOnlyList<ReceivedItem> ReadItems(byte[] signedBatch)
    {
        var items = SignedBatch
            .TakeItems(signedBatch)
            .Select(ReadItem)
            .ToList();
        return items.Count(received => received.IsFaultReport) > 1
            ? items.ConvertAll(QuarantineFaultReport)
            : items;
    }

    private ReceivedItem ReadItem(ByteString bytes, int index)
    {
        var item = new Item();
        try
        {
            item.MergeFrom(bytes);
        }
        catch (InvalidProtocolBufferException failure)
        {
            return new ReceivedItem(index, item, $"unreadable: {failure.Message}");
        }

        var reason = FindQuarantineReason(item);
        var received = new ReceivedItem(index, item, reason);
        return received.GoodFaultReport is null
            ? received
            : _faultReportCheck.CheckReport(index, item);
    }

    private string? FindQuarantineReason(Item item)
    {
        var brokenRules = _itemValidator
            .Validate(item)
            .Errors
            .Select(failure => $"{failure.PropertyName}: {failure.ErrorMessage}");
        var brokenBounds = _sizeValidator
            .Validate(item)
            .Select(violation => $"{violation.Path}: {violation.Rule}");
        var reason = string.Join("; ", brokenRules.Concat(brokenBounds));
        return reason.Length == 0 ? null : reason;
    }

    /// <summary>
    /// Of several FAULT_REPORTs none is chosen: a reply names the lines of one fault record only (HLD 6.6). Each goes to
    /// the quarantine as it came, with its own faults named too; an item of another type stays as it is.
    /// </summary>
    private static ReceivedItem QuarantineFaultReport(ReceivedItem received)
    {
        if (!received.IsFaultReport)
        {
            return received;
        }

        var reason = received.Faults is { } ownFaults
            ? $"{_severalFaultReports}; {ownFaults}"
            : _severalFaultReports;
        return new ReceivedItem(received.Index, received.ItemAsItCame, reason);
    }
}
