using System.Diagnostics;
using Google.Protobuf;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Wire;

namespace Ubisum.Gateway.Host;

/// <summary>
/// Writes the reply to a batch, before its check and its signature (HLD 6.6, 6.7); pure. The commands come with
/// slice 4.
/// </summary>
internal static class ReplyWriter
{
    public static Reply Write(BatchOutcome outcome, AnsweredBatch batch, DateTimeOffset serverTime)
    {
        var reply = WriteHeader(batch, serverTime);
        WriteOutcome(reply, outcome, batch.BatchId);
        return reply;
    }

    /// <summary>What every reply carries, a refusal and a deferral too: the device sets its clock from each.</summary>
    private static Reply WriteHeader(AnsweredBatch batch, DateTimeOffset serverTime) =>
        new()
        {
            V = batch.Version,
            DeviceId = ByteString.CopyFrom(batch.DeviceId.ToBigEndianBytes()),
            BatchDigest = batch.Digest,
            ServerTimeUnixS = serverTime.ToUnixTimeSeconds(),
        };

    private static void WriteOutcome(Reply reply, BatchOutcome outcome, uint batchId)
    {
        switch (outcome)
        {
            case BatchOutcome.Acknowledged acknowledged:
                reply.AckBatch = batchId;
                reply.FaultAck = ToFaultAck(acknowledged.StoredFaults);
                break;
            case BatchOutcome.Refused refused:
                reply.RefusedBatch = batchId;
                reply.RefusalReason = refused.Reason;
                break;
            case BatchOutcome.Deferred deferred:
                reply.DeferredBatch = batchId;
                reply.RetryAfterS = deferred.RetryAfterSeconds;
                break;
            default:
                throw new UnreachableException(
                    $"An outcome the writer does not know: {outcome.GetType().Name}");
        }
    }

    /// <summary>Null leaves the field out: with nothing to acknowledge no <c>fault_ack</c> is sent (HLD 6.6).</summary>
    private static FaultAck? ToFaultAck(StoredFaults? stored) =>
        stored is null
            ? null
            : new FaultAck { RecordId = stored.RecordId, FaultIds = { stored.FaultIds } };
}
