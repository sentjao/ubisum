using Microsoft.AspNetCore.Http;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Edge.Tests;

/// <summary>The envelope on an internal call's request and back (Kernel spec 2.8 path 3), without a host.</summary>
public sealed class EnvelopeHttpExtensionsTests
{
    private static readonly Guid _deviceId = new("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d");

    private sealed record Heartbeat(int Battery);

    private static Message<Heartbeat> Origin(uint batch)
    {
        var id = Ids.DeviceBatch(_deviceId, batch);
        var received = new DateTimeOffset(2026, 12, 24, 9, 15, 30, 123, TimeSpan.Zero);
        return new Message<Heartbeat>(id, id, id, received, new Actor.Device(_deviceId), new Heartbeat(87));
    }

    [Fact]
    public void The_message_crosses_a_request_unchanged()
    {
        var message = Origin(1042);
        using var request = new HttpRequestMessage();

        request.Headers.SetEnvelope(message, contractVersion: 3);
        var envelope = AsReceived(request).ReadEnvelope();

        Assert.Equal(3, envelope.ContractVersion);
        Assert.Equal(message, envelope.ToMessage(message.Body) with { ParkedParts = message.ParkedParts });
    }

    [Fact]
    public void A_second_envelope_replaces_the_first_whole()
    {
        using var request = new HttpRequestMessage();
        request.Headers.SetEnvelope(Origin(1042) with { RequestHash = new byte[32] }, contractVersion: 1);

        request.Headers.SetEnvelope(Origin(1043), contractVersion: 1);
        var envelope = AsReceived(request).ReadEnvelope();

        Assert.Equal(Origin(1043).Id, envelope.Id);
        Assert.Null(envelope.RequestHash);
    }

    [Fact]
    public void The_requests_other_headers_stay()
    {
        using var request = new HttpRequestMessage();
        request.Headers.Add("traceparent", "00-0af7651916cd43dd8448eb211c80319c-b7ad6b7169203331-01");

        request.Headers.SetEnvelope(Origin(1042), contractVersion: 1);

        Assert.True(request.Headers.Contains("traceparent"));
    }

    [Fact]
    public void A_message_that_cannot_be_written_leaves_the_request_as_it_was()
    {
        using var request = new HttpRequestMessage();
        request.Headers.SetEnvelope(Origin(1042), contractVersion: 1);

        Assert.Throws<ArgumentOutOfRangeException>(() => request.Headers.SetEnvelope(Origin(1043), contractVersion: 0));

        Assert.Equal(Origin(1042).Id, AsReceived(request).ReadEnvelope().Id);
    }

    [Fact]
    public void A_received_header_that_is_repeated_or_missing_is_refused()
    {
        using var request = new HttpRequestMessage();
        request.Headers.SetEnvelope(Origin(1042), contractVersion: 1);
        var headers = AsReceived(request);
        headers.Append(UbiHeaders.MessageId, headers[UbiHeaders.MessageId]);
        headers.Remove(UbiHeaders.Actor);

        var refusal = Assert.Throws<MalformedEnvelopeException>(() => headers.ReadEnvelope());

        Assert.Equal(
            [new BadHeader(UbiHeaders.MessageId, HeaderProblem.Malformed), new BadHeader(UbiHeaders.Actor, HeaderProblem.Missing)],
            refusal.Headers);
    }

    /// <summary>The request's headers as ASP.NET Core gives them to the receiver.</summary>
    private static HeaderDictionary AsReceived(HttpRequestMessage request)
    {
        var received = new HeaderDictionary();
        foreach (var (name, values) in request.Headers)
        {
            received[name] = values.ToArray();
        }

        return received;
    }
}
