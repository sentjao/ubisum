using Microsoft.Extensions.Logging;
using Orleans;
using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel;
using Ubisum.Kernel.Runners;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>A device's grain; its key is the device's ID.</summary>
public interface IDeviceGrain : IGrainWithGuidKey
{
    /// <summary>Takes a batch: everything in it that is new is committed before the answer (HLD 4.6).</summary>
    Task<HandlingResult> TakeBatchAsync(Message<DeviceBatch> batch);
}

/// <summary>
/// It calls the runner itself, without <c>DecidingGrain</c>, whose decider has no rows (Kernel spec 4.2). The decider,
/// the reader and the loader are stateless, so one of each serves every device.
/// </summary>
internal sealed class DeviceGrain(
    InputRunner<IDeviceConnectivityStore> runner,
    ILogger<DeviceGrain> log) : Grain, IDeviceGrain
{
    private static readonly DeviceBatchDecider _decider = new();

    private static readonly BatchReader _batchReader = new();

    private static readonly DeviceBatchLoader _loader = new(_batchReader);

    public async Task<HandlingResult> TakeBatchAsync(Message<DeviceBatch> batch)
    {
        var result = await runner.FactAsync(_decider, _loader, this.GetPrimaryKey(), batch);
        if (result is HandlingResult.Done)
        {
            _batchReader
                .ReadItems(batch.Body.SignedBatch!)
                .ToList()
                .ForEach(WarnIfNotProcessed);
        }

        return result;
    }

    /// <summary>After the commit: only then are the items acknowledged, and the device forgets them.</summary>
    private void WarnIfNotProcessed(ReceivedItem received)
    {
        var item = received.Item;
        if (received.QuarantineReason is { } reason)
        {
            log.ItemQuarantinedWarn(this.GetPrimaryKey(), item.Seq, received.Index, reason);
        }
        else if (!ItemTypes.IsHandled(item.BodyCase))
        {
            log.ItemNotHandledWarn(this.GetPrimaryKey(), item.Seq, item.BodyCase);
        }
        else if (received.LeftOut is { } leftOut)
        {
            log.PartsLeftOutWarn(this.GetPrimaryKey(), item.Seq, received.Index, leftOut.Reason);
        }
    }
}
