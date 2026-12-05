using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// The golden samples of the wire (Kernel spec 1.4 item 1): a fixed message gives exactly the committed headers, and
/// the committed headers give the message back. The files in Samples/ are never edited; CI fails a PR that changes or
/// deletes one. A new form gets a new file beside the old.
/// </summary>
public class GoldenSampleTests
{
    private static readonly Dictionary<string, string> FixedMessage = new()
    {
        [UbiHeaders.MessageId] = UbiHeaderFormat.FormatId(MessageId.Received(Guid.Parse("11111111-1111-4111-8111-111111111111"))),
        [UbiHeaders.CorrelationId] = UbiHeaderFormat.FormatId(MessageId.Received(Guid.Parse("22222222-2222-4222-8222-222222222222"))),
        [UbiHeaders.CausationId] = UbiHeaderFormat.FormatId(MessageId.Received(Guid.Parse("33333333-3333-4333-8333-333333333333"))),
        [UbiHeaders.ReceivedAt] = UbiHeaderFormat.FormatReceivedAt(
            new DateTimeOffset(2026, 12, 3, 12, 0, 0, 123, TimeSpan.Zero)),
        [UbiHeaders.Actor] = UbiHeaderFormat.FormatActor(
            new Actor.Person(Guid.Parse("44444444-4444-4444-8444-444444444444"))),
        [UbiHeaders.ContractVersion] = UbiHeaderFormat.FormatContractVersion(1),
        [UbiHeaders.RequestHash] = UbiHeaderFormat.FormatRequestHash(
            SHA256.HashData(Encoding.UTF8.GetBytes("""{"reason":"Stolen"}"""))),
    };

    private static readonly Dictionary<string, Actor> FixedActors = new()
    {
        ["person"] = new Actor.Person(Guid.Parse("44444444-4444-4444-8444-444444444444")),
        ["staff"] = new Actor.Staff(Guid.Parse("55555555-5555-4555-8555-555555555555")),
        ["device"] = new Actor.Device(Guid.Parse("66666666-6666-4666-8666-666666666666")),
        ["login"] = new Actor.Login(Guid.Parse("77777777-7777-4777-8777-777777777777")),
        ["system"] = Actor.System.Instance,
    };

    [Fact]
    public void The_fixed_message_gives_exactly_the_committed_headers() =>
        Assert.Equal(Sample("headers.v1.json"), FixedMessage);

    [Fact]
    public void The_committed_headers_give_the_fixed_message_back()
    {
        var headers = Sample("headers.v1.json");

        Assert.True(UbiHeaderFormat.TryParseId(headers[UbiHeaders.MessageId], out _));
        Assert.True(UbiHeaderFormat.TryParseId(headers[UbiHeaders.CorrelationId], out _));
        Assert.True(UbiHeaderFormat.TryParseId(headers[UbiHeaders.CausationId], out _));
        Assert.True(UbiHeaderFormat.TryParseReceivedAt(headers[UbiHeaders.ReceivedAt], out var receivedAt));
        Assert.True(UbiHeaderFormat.TryParseActor(headers[UbiHeaders.Actor], out var actor));
        Assert.True(UbiHeaderFormat.TryParseContractVersion(headers[UbiHeaders.ContractVersion], out var version));
        Assert.True(UbiHeaderFormat.TryParseRequestHash(headers[UbiHeaders.RequestHash], out var hash));

        Assert.Equal(FixedMessage[UbiHeaders.ReceivedAt], UbiHeaderFormat.FormatReceivedAt(receivedAt));
        Assert.Equal(FixedMessage[UbiHeaders.Actor], UbiHeaderFormat.FormatActor(actor));
        Assert.Equal(1, version);
        Assert.Equal(FixedMessage[UbiHeaders.RequestHash], UbiHeaderFormat.FormatRequestHash(hash));
    }

    [Fact]
    public void Every_actor_kind_gives_exactly_its_committed_string() =>
        Assert.Equal(
            Sample("actors.v1.json"),
            FixedActors.ToDictionary(pair => pair.Key, pair => UbiHeaderFormat.FormatActor(pair.Value)));

    [Fact]
    public void Every_committed_actor_string_gives_its_actor_back() =>
        Assert.All(Sample("actors.v1.json"), pair =>
        {
            Assert.True(UbiHeaderFormat.TryParseActor(pair.Value, out var actor));
            Assert.Equal(FixedActors[pair.Key], actor);
        });

    private static Dictionary<string, string> Sample(string file) =>
        JsonSerializer.Deserialize<Dictionary<string, string>>(
            File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Samples", file)))!;
}
