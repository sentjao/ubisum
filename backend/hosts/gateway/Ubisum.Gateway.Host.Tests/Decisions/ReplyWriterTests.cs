using Google.Protobuf;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.Gateway.Host.Tests;

/// <summary>
/// Each test compares the whole reply, so a field too many fails it as well as a missing one. The batch is batch 17 of
/// the contract's vector (contracts/device/samples/protocol/v1/vectors/batch-envelope.json).
/// </summary>
public class ReplyWriterTests
{
    private const long _serverTimeUnixS = 1794562202;

    private static readonly DateTimeOffset _serverTime =
        DateTimeOffset.FromUnixTimeSeconds(_serverTimeUnixS);

    private static readonly ByteString _digest = BytesOf("eb4f139992cc6ea6d003cfbbd827b772");
    private static readonly Guid _device = Guid.Parse("7e57de71-ce00-4000-8000-000000000001");
    private static readonly AnsweredBatch _batch = new(Version: 1, _device, BatchId: 17, _digest);

    [Fact]
    public void AnAcknowledgementNamesTheBatch()
    {
        var reply = ReplyWriter.Write(new BatchOutcome.Acknowledged(), _batch, _serverTime);

        var expected = Header();
        expected.AckBatch = 17;
        Assert.Equal(expected, reply);
    }

    [Fact]
    public void AnAcknowledgementListsTheStoredFaults()
    {
        var stored = new StoredFaults(RecordId: 3, FaultIds: [1, 2, 5]);

        var reply = ReplyWriter.Write(new BatchOutcome.Acknowledged(stored), _batch, _serverTime);

        var expected = Header();
        expected.AckBatch = 17;
        expected.FaultAck = new FaultAck { RecordId = 3, FaultIds = { 1, 2, 5 } };
        Assert.Equal(expected, reply);
    }

    [Theory]
    [InlineData(BatchRefusalReason.UnknownDevice)]
    [InlineData(BatchRefusalReason.ServerFault)]
    public void ARefusalNamesTheBatchAndTheReason(BatchRefusalReason reason)
    {
        var reply = ReplyWriter.Write(new BatchOutcome.Refused(reason), _batch, _serverTime);

        var expected = Header();
        expected.RefusedBatch = 17;
        expected.RefusalReason = reason;
        Assert.Equal(expected, reply);
    }

    [Fact]
    public void ADeferralNamesTheBatchAndTheWait()
    {
        var reply = ReplyWriter.Write(new BatchOutcome.Deferred(RetryAfterSeconds: 5), _batch, _serverTime);

        var expected = Header();
        expected.DeferredBatch = 17;
        expected.RetryAfterS = 5;
        Assert.Equal(expected, reply);
    }

    /// <summary>A refusal of a version we do not know carries that version, not ours (HLD 6.7).</summary>
    [Fact]
    public void TheReplyCarriesTheBatchsOwnVersion()
    {
        var foreign = _batch with { Version = 9 };
        var refusal = new BatchOutcome.Refused(BatchRefusalReason.UnsupportedVersion);

        var reply = ReplyWriter.Write(refusal, foreign, _serverTime);

        Assert.Equal(9u, reply.V);
    }

    [Fact]
    public void TheServerTimeIsUtcInWholeSeconds()
    {
        var inIsrael = _serverTime.AddMilliseconds(999).ToOffset(TimeSpan.FromHours(2));

        var reply = ReplyWriter.Write(new BatchOutcome.Acknowledged(), _batch, inIsrael);

        Assert.Equal(_serverTimeUnixS, reply.ServerTimeUnixS);
    }

    /// <summary>The device's id as the wire carries it: the bytes as the text reads (Kernel spec 2.9).</summary>
    private static Reply Header() =>
        new()
        {
            V = 1,
            DeviceId = BytesOf("7e57de71ce0040008000000000000001"),
            BatchDigest = _digest,
            ServerTimeUnixS = _serverTimeUnixS,
        };

    private static ByteString BytesOf(string hex) =>
        ByteString.CopyFrom(Convert.FromHexString(hex));
}
