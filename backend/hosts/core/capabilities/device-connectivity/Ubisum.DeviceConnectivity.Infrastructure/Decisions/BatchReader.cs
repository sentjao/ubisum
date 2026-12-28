using Google.Protobuf;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Reads a signed batch (HLD 6.3, stages 5 and 7): each item is read and checked by itself, so that a bad one never sinks
/// the good ones beside it. Pure. The constructor throws if the .proto holds a bound that nobody checks.
/// </summary>
internal sealed class BatchReader
{
    private readonly FaultReportCheck _faultReportCheck = new();

    private readonly ItemValidator _itemValidator = new();

    private readonly ProtoSizeValidator _sizeValidator = new(Item.Descriptor);

    public IReadOnlyList<ReceivedItem> ReadItems(byte[] signedBatch) =>
        SignedBatch
            .TakeItems(signedBatch)
            .Select(ReadItem)
            .ToList();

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
        return reason is null && item.BodyCase == Item.BodyOneofCase.FaultReport
            ? _faultReportCheck.CheckReport(index, item)
            : new ReceivedItem(index, item, reason);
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
}
