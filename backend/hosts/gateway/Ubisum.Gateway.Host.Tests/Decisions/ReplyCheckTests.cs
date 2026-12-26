using Google.Protobuf;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.Gateway.Host.Tests;

/// <summary>
/// Each case breaks a sound reply of the writer's in one place and names the one rule it breaks, so a rule that fails on
/// more than its own case is seen too.
/// </summary>
public class ReplyCheckTests
{
    private const long _floorUnixS = 1767225600;

    private static readonly ReplyCheck _check = new();

    private static readonly Dictionary<string, BatchOutcome> _outcomes = new()
    {
        ["an acknowledgement"] = new BatchOutcome.Acknowledged(),
        ["an acknowledgement with one fault"] = Acknowledged(faults: 1),
        ["an acknowledgement with the most faults"] = Acknowledged(faults: 34),
        ["a refusal"] = new BatchOutcome.Refused(BatchRefusalReason.ServerFault),
        ["a deferral"] = new BatchOutcome.Deferred(RetryAfterSeconds: 5),
    };

    private static readonly Dictionary<string, (Action<Reply> Break, ReplyViolation Cause)>
        _brokenCores = new()
        {
            ["no version"] = (reply => reply.ClearV(), new("v", "missing or 0")),
            ["version 0"] = (reply => reply.V = 0, new("v", "missing or 0")),
            ["no device"] = (reply => reply.ClearDeviceId(), new("device_id", "missing")),
            ["an empty device"] =
                (reply => reply.DeviceId = Bytes(0), new("device_id", "bytes.len = 16")),
            ["a short device"] =
                (reply => reply.DeviceId = Bytes(15), new("device_id", "bytes.len = 16")),
            ["a long device"] =
                (reply => reply.DeviceId = Bytes(17), new("device_id", "bytes.len = 16")),
            ["no digest"] = (reply => reply.ClearBatchDigest(), new("batch_digest", "missing")),
            ["a short digest"] =
                (reply => reply.BatchDigest = Bytes(15), new("batch_digest", "bytes.len = 16")),
            ["a whole SHA-256"] =
                (reply => reply.BatchDigest = Bytes(32), new("batch_digest", "bytes.len = 16")),
            ["no outcome"] = (reply => reply.ClearAckBatch(), NotOneOutcome()),
            ["acknowledged and refused"] = (RefuseWithReason, NotOneOutcome()),
            ["acknowledged and deferred"] = (reply => reply.DeferredBatch = 17, NotOneOutcome()),
            ["refused and deferred"] = (RefuseAndDefer, NotOneOutcome()),
            ["a reason without a refusal"] =
                (reply => reply.RefusalReason = BatchRefusalReason.Blocked, WrongReason()),
            ["a refusal without a reason"] = (RefuseWithoutReason, WrongReason()),
        };

    private static readonly Dictionary<string, (Action<Reply> Break, ReplyViolation Cause)>
        _badFaultAcks = new()
        {
            ["no record"] = (reply => reply.FaultAck.ClearRecordId(), NoRecord()),
            ["record 0"] = (reply => reply.FaultAck.RecordId = 0, NoRecord()),
            ["no faults"] =
                (reply => reply.FaultAck.FaultIds.Clear(), new("fault_ack.fault_ids", "empty")),
            ["fault 0"] =
                (reply => reply.FaultAck.FaultIds.Add(0), new("fault_ack.fault_ids[1]", "0")),
            ["one fault too many"] =
                (
                    reply => reply.FaultAck = Written(Acknowledged(faults: 35)).FaultAck,
                    new("fault_ack.fault_ids", "repeated.max_items = 34")),
            ["in a refusal"] = (TurnIntoRefusal, new("fault_ack", "without ack_batch")),
            ["in a deferral"] = (TurnIntoDeferral, new("fault_ack", "without ack_batch")),
        };

    public static TheoryData<string> Outcomes =>
        new(_outcomes.Keys);

    public static TheoryData<string> BrokenCores =>
        new(_brokenCores.Keys);

    public static TheoryData<string> BadFaultAcks =>
        new(_badFaultAcks.Keys);

    [Theory]
    [MemberData(nameof(Outcomes))]
    public void AReplyOfTheWriterIsSignedWhole(string outcome)
    {
        var reply = Written(_outcomes[outcome]);

        var verdict = _check.BeforeSigning(reply);

        AssertSigned(verdict, reply, leftOut: []);
    }

    /// <summary>The header is the same in every version, so a refusal of a version we do not know passes.</summary>
    [Fact]
    public void ARefusalOfAnUnknownVersionIsSigned()
    {
        var reply = Written(new BatchOutcome.Refused(BatchRefusalReason.UnsupportedVersion));
        reply.V = 9;

        var verdict = _check.BeforeSigning(reply);

        AssertSigned(verdict, reply, leftOut: []);
    }

    [Theory]
    [MemberData(nameof(BrokenCores))]
    public void AReplyWithABrokenCoreIsNotSigned(string broken)
    {
        var (breakIt, cause) = _brokenCores[broken];
        var reply = Written(new BatchOutcome.Acknowledged());
        breakIt(reply);

        var verdict = _check.BeforeSigning(reply);

        var refused = Assert.IsType<ReplyVerdict.DoNotSign>(verdict);
        Assert.Equal([cause], refused.Causes);
    }

    [Theory]
    [InlineData(null)]
    [InlineData(0L)]
    [InlineData(_floorUnixS - 1)]
    public void ABadServerTimeIsLeftOutAndTheRestIsSigned(long? serverTime)
    {
        var sound = Written(Acknowledged(faults: 1));
        sound.ClearServerTimeUnixS();
        var reply = sound.Clone();
        if (serverTime is { } unixS)
        {
            reply.ServerTimeUnixS = unixS;
        }

        var verdict = _check.BeforeSigning(reply);

        AssertSigned(verdict, sound, leftOut: [BadServerTime()]);
    }

    [Fact]
    public void TheFloorItselfIsAGoodServerTime()
    {
        var reply = Written(new BatchOutcome.Acknowledged());
        reply.ServerTimeUnixS = _floorUnixS;

        var verdict = _check.BeforeSigning(reply);

        AssertSigned(verdict, reply, leftOut: []);
    }

    [Theory]
    [MemberData(nameof(BadFaultAcks))]
    public void ABadFaultAckIsLeftOutAndTheRestIsSigned(string bad)
    {
        var (breakIt, cause) = _badFaultAcks[bad];
        var reply = Written(Acknowledged(faults: 1));
        breakIt(reply);
        var sound = reply.Clone();
        sound.FaultAck = null;

        var verdict = _check.BeforeSigning(reply);

        AssertSigned(verdict, sound, leftOut: [cause]);
    }

    [Fact]
    public void BothPartsAreLeftOutTogether()
    {
        var reply = Written(Acknowledged(faults: 0));
        reply.ClearServerTimeUnixS();
        var sound = reply.Clone();
        sound.FaultAck = null;

        var verdict = _check.BeforeSigning(reply);

        AssertSigned(verdict, sound, [BadServerTime(), new("fault_ack.fault_ids", "empty")]);
    }

    [Fact]
    public void TheCallersReplyStaysAsItWas()
    {
        var reply = Written(Acknowledged(faults: 0));
        reply.ServerTimeUnixS = 0;
        var before = reply.Clone();

        _check.BeforeSigning(reply);

        Assert.Equal(before, reply);
    }

    private static void AssertSigned(
        ReplyVerdict verdict,
        Reply expected,
        IReadOnlyList<ReplyViolation> leftOut)
    {
        var sign = Assert.IsType<ReplyVerdict.Sign>(verdict);
        Assert.Equal(expected, sign.Reply);
        Assert.Equal(leftOut, sign.LeftOut);
    }

    private static Reply Written(BatchOutcome outcome)
    {
        var batch = new AnsweredBatch(Version: 1, Guid.NewGuid(), BatchId: 17, Digest: Bytes(16));
        return ReplyWriter.Write(outcome, batch, DateTimeOffset.FromUnixTimeSeconds(1794562202));
    }

    private static BatchOutcome Acknowledged(int faults)
    {
        var ids = Enumerable.Range(1, faults).Select(id => (uint)id);
        return new BatchOutcome.Acknowledged(new StoredFaults(RecordId: 3, [.. ids]));
    }

    private static void RefuseWithReason(Reply reply)
    {
        reply.RefusedBatch = 17;
        reply.RefusalReason = BatchRefusalReason.Blocked;
    }

    private static void RefuseAndDefer(Reply reply)
    {
        TurnIntoRefusal(reply);
        reply.DeferredBatch = 17;
    }

    private static void RefuseWithoutReason(Reply reply)
    {
        TurnIntoRefusal(reply);
        reply.ClearRefusalReason();
    }

    private static void TurnIntoRefusal(Reply reply)
    {
        reply.ClearAckBatch();
        RefuseWithReason(reply);
    }

    private static void TurnIntoDeferral(Reply reply)
    {
        reply.ClearAckBatch();
        reply.DeferredBatch = 17;
    }

    private static ReplyViolation NotOneOutcome() =>
        new("ack_batch, refused_batch, deferred_batch", "not exactly one of them");

    private static ReplyViolation WrongReason() =>
        new("refusal_reason", "without refused_batch, or missing with it");

    private static ReplyViolation NoRecord() =>
        new("fault_ack.record_id", "missing or 0");

    private static ReplyViolation BadServerTime() =>
        new("server_time_unix_s", "missing or before 2026-01-01");

    private static ByteString Bytes(int length) =>
        ByteString.CopyFrom(new byte[length]);
}
