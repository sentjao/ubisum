using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Tests;

/// <summary>The envelope to its <c>ubi-*</c> headers and back (Kernel spec 2.8), against Wire's golden sample.</summary>
public sealed class EnvelopeHeadersTests
{
    private sealed record Heartbeat(int Battery);

    /// <summary>The sample's message: an owner action, so it has every header.</summary>
    private static readonly Message<Heartbeat> _ownerAction = new(
        Id("11111111-1111-4111-8111-111111111111"),
        Id("22222222-2222-4222-8222-222222222222"),
        Id("33333333-3333-4333-8333-333333333333"),
        new DateTimeOffset(2026, 12, 3, 12, 0, 0, 123, TimeSpan.Zero),
        new Actor.Person(Guid.Parse("44444444-4444-4444-8444-444444444444")),
        new Heartbeat(87))
    {
        RequestHash = SHA256.HashData(Encoding.UTF8.GetBytes("""{"reason":"Stolen"}""")),
    };

    private static readonly Message<Heartbeat> _otherInput = _ownerAction with { RequestHash = null };

    public static TheoryData<string> EveryHeader => [.. EnvelopeHeaders.ToHeaders(_ownerAction, contractVersion: 1).Keys];

    public static TheoryData<string> RequiredHeaders =>
        [.. EnvelopeHeaders.ToHeaders(_otherInput, contractVersion: 1).Where(header => header.Value is not null).Select(header => header.Key)];

    [Fact]
    public void A_message_gives_exactly_the_golden_headers() =>
        Assert.Equal(Sample(), EnvelopeHeaders.ToHeaders(_ownerAction, contractVersion: 1));

    [Fact]
    public void The_golden_headers_give_the_message_back()
    {
        var envelope = Read(Sample());
        var message = envelope.ToMessage(_ownerAction.Body);

        Assert.Equal(1, envelope.ContractVersion);
        Assert.Equal(_ownerAction.RequestHash, message.RequestHash);
        Assert.Equal(_ownerAction, message with { RequestHash = _ownerAction.RequestHash, ParkedParts = _ownerAction.ParkedParts });
    }

    [Fact]
    public void Any_other_input_has_every_header_too_with_no_request_hash()
    {
        var headers = EnvelopeHeaders.ToHeaders(_otherInput, contractVersion: 1);

        Assert.Equal(Sample().Keys.ToHashSet(), headers.Keys.ToHashSet());
        Assert.Null(headers[UbiHeaders.RequestHash]);
        Assert.Null(Read(headers).RequestHash);
    }

    [Fact]
    public void The_version_is_the_one_the_sender_passed() =>
        Assert.Equal(12, Read(EnvelopeHeaders.ToHeaders(_ownerAction, contractVersion: 12)).ContractVersion);

    [Theory]
    [MemberData(nameof(RequiredHeaders))]
    public void A_missing_header_is_named(string name) =>
        AssertRefused(Changed(name), new BadHeader(name, HeaderProblem.Missing));

    [Theory]
    [MemberData(nameof(EveryHeader))]
    public void A_malformed_header_is_named(string name) =>
        AssertRefused(Changed(name, "not-this"), new BadHeader(name, HeaderProblem.Malformed));

    [Theory]
    [MemberData(nameof(EveryHeader))]
    public void An_empty_header_is_malformed_not_missing(string name) =>
        AssertRefused(Changed(name, ""), new BadHeader(name, HeaderProblem.Malformed));

    [Theory]
    [MemberData(nameof(EveryHeader))]
    public void A_repeated_header_is_malformed_also_with_equal_values(string name) =>
        AssertRefused(Changed(name, Sample()[name], Sample()[name]), new BadHeader(name, HeaderProblem.Malformed));

    [Fact]
    public void One_exception_names_every_bad_header_and_no_value()
    {
        var headers = AsReceived(Sample());
        headers.Remove(UbiHeaders.CorrelationId);
        headers[UbiHeaders.Actor] = ["somebody"];
        headers[UbiHeaders.RequestHash] = ["c0ffee"];

        var refusal = AssertRefused(
            headers,
            new BadHeader(UbiHeaders.CorrelationId, HeaderProblem.Missing),
            new BadHeader(UbiHeaders.Actor, HeaderProblem.Malformed),
            new BadHeader(UbiHeaders.RequestHash, HeaderProblem.Malformed));

        Assert.Equal(
            $"The message's envelope is refused: {UbiHeaders.CorrelationId} is missing, {UbiHeaders.Actor} is malformed, " +
            $"{UbiHeaders.RequestHash} is malformed.",
            refusal.Message);
    }

    private static MalformedEnvelopeException AssertRefused(Dictionary<string, string?[]> headers, params BadHeader[] expected)
    {
        var refusal = Assert.Throws<MalformedEnvelopeException>(() => Read(headers));
        Assert.Equal(expected, refusal.Headers);
        return refusal;
    }

    /// <summary>The sample's headers with one of them given these values; none: it did not come.</summary>
    private static Dictionary<string, string?[]> Changed(string name, params string?[] values)
    {
        var headers = AsReceived(Sample());
        headers[name] = values;
        return headers;
    }

    /// <summary>A null value is a header the sender does not set.</summary>
    private static Dictionary<string, string?[]> AsReceived(IReadOnlyDictionary<string, string?> headers) =>
        headers.Where(header => header.Value is not null).ToDictionary(header => header.Key, header => new[] { header.Value });

    private static ReceivedEnvelope Read(IReadOnlyDictionary<string, string?> headers) => Read(AsReceived(headers));

    private static ReceivedEnvelope Read(Dictionary<string, string?[]> headers) =>
        EnvelopeHeaders.ToReceivedEnvelope(name => headers.GetValueOrDefault(name, []));

    private static MessageId Id(string text) =>
        MessageId.TryParse(text, out var id) ? id : throw new ArgumentException($"Not an Id: '{text}'.", nameof(text));

    private static Dictionary<string, string?> Sample() =>
        JsonSerializer.Deserialize<Dictionary<string, string?>>(
            File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "WireSamples", "headers.v1.json")), WireJson.StrictForSamples)!;
}
