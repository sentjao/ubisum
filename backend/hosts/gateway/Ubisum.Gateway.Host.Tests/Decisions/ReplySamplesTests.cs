using System.Runtime.CompilerServices;
using System.Text.Json;
using Google.Protobuf;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Wire;

namespace Ubisum.Gateway.Host.Tests;

/// <summary>
/// The good reply samples shared with the firmware (HLD 14.4): the writer and the check before signing give exactly the
/// committed payloads, contracts/device/samples/protocol/v1/good/reply/*.payload.bin. Each answers batch 17 of the
/// contract's vector, so one sent batch serves them all. The contract's generator signs them.
/// </summary>
public class ReplySamplesTests
{
    private const string _extension = ".payload.bin";

    /// <summary>The server time of the contract's reply vector.</summary>
    private static readonly DateTimeOffset _serverTime =
        DateTimeOffset.FromUnixTimeSeconds(1794562202);

    /// <summary>A sample is never changed: a new reply gets a new line and a new file.</summary>
    private static readonly Dictionary<string, BatchOutcome> _samples = new()
    {
        ["ack-plain"] = new BatchOutcome.Acknowledged(),
        ["ack-fault-ack"] =
            new BatchOutcome.Acknowledged(new StoredFaults(RecordId: 2, FaultIds: [1, 2, 130])),
        ["refused-unknown-device"] = new BatchOutcome.Refused(BatchRefusalReason.UnknownDevice),
        ["refused-bad-signature"] = new BatchOutcome.Refused(BatchRefusalReason.BadSignature),
        ["refused-server-fault"] = new BatchOutcome.Refused(BatchRefusalReason.ServerFault),
        ["deferred-plain"] = new BatchOutcome.Deferred(RetryAfterSeconds: 5),
    };

    public static TheoryData<string> Samples =>
        new(_samples.Keys);

    [Theory]
    [MemberData(nameof(Samples))]
    public void TheWriterGivesExactlyTheCommittedPayload(string sample)
    {
        var committed = File.ReadAllBytes(CommittedFile(sample));

        var payload = WritePayload(sample);

        Assert.Equal(committed, payload);
    }

    /// <summary>A payload that no line above gives would be signed as a good one all the same.</summary>
    [Fact]
    public void EveryCommittedPayloadIsTheWriters()
    {
        var committed = Directory.GetFiles(CommittedFolder(), $"*{_extension}");

        var names = committed.Select(file => Path.GetFileName(file).Replace(_extension, ""));

        Assert.Equal(_samples.Keys.Order(), names.Order());
    }

    /// <summary>
    /// Not a test: writes the payload of each new line above into the contract's folder, and never touches a file that
    /// is there. By hand only: <c>dotnet run --project Ubisum.Gateway.Host.Tests -- -explicit only</c>, then
    /// <c>python -m samplegen</c> signs it.
    /// </summary>
    [Fact(Explicit = true)]
    public void WriteTheMissingPayloads()
    {
        var folder = Directory.CreateDirectory(ContractFolder()).FullName;
        foreach (var sample in _samples.Keys)
        {
            var file = Path.Combine(folder, sample + _extension);
            if (!File.Exists(file))
            {
                File.WriteAllBytes(file, WritePayload(sample));
            }
        }
    }

    private static byte[] WritePayload(string sample)
    {
        var reply = ReplyWriter.Write(_samples[sample], ReadTheVectorsBatch(), _serverTime);
        var verdict = new ReplyCheck().BeforeSigning(reply);
        var sign = Assert.IsType<ReplyVerdict.Sign>(verdict);
        Assert.Empty(sign.LeftOut);
        return sign.Reply.ToByteArray();
    }

    private static AnsweredBatch ReadTheVectorsBatch()
    {
        var path = Path.Combine(AppContext.BaseDirectory, "Vectors", "batch-envelope.json");
        using var vector = JsonDocument.Parse(File.ReadAllBytes(path));
        var batch = Batch.Parser.ParseFrom(BytesOf(vector, "payload"));
        return new AnsweredBatch(
            batch.V,
            BytesOf(vector, "kid").ToBigEndianGuid(),
            batch.BatchId,
            ByteString.CopyFrom(BytesOf(vector, "batch_digest")));
    }

    private static byte[] BytesOf(JsonDocument vector, string field) =>
        Convert.FromHexString(vector.RootElement.GetProperty(field).GetString()!);

    private static string CommittedFile(string sample) =>
        Path.Combine(CommittedFolder(), sample + _extension);

    /// <summary>The build's copy of the contract's folder.</summary>
    private static string CommittedFolder() =>
        Path.Combine(AppContext.BaseDirectory, "GoodReplies");

    private static string ContractFolder([CallerFilePath] string thisFile = "") =>
        Path.Combine(
            Path.GetDirectoryName(thisFile)!,
            "../../../../../contracts/device/samples/protocol/v1/good/reply");
}
