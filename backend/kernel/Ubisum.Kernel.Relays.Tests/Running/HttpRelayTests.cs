using System.Text.Json;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>An internal call's answers (Kernel spec 1.10, 2.8 path 3, 9.2), over HTTP through a silo.</summary>
public sealed class HttpRelayTests(RelayHost host) : IClassFixture<RelayHost>
{
    private const string _report = "/internal/doors/report";

    [Fact]
    public async Task The_message_reaches_its_grain_whole_and_the_answer_comes_back()
    {
        var sent = Messages.Reported() with { RequestHash = [.. Enumerable.Range(0, 32).Select(i => (byte)i)] };

        var answer = await host.SendAsync(_report, sent);

        Assert.Equal(new RelayAnswer(200, "application/json", null, """{"result":"done"}"""), answer);
        var received = host.Received.Of(sent.Body.DeviceId)!;
        Assert.Equal(sent.RequestHash, received.RequestHash);
        Assert.Equal(sent.Body.Readings, received.Body.Readings);
        Assert.Equal(
            sent,
            received with { RequestHash = sent.RequestHash, ParkedParts = sent.ParkedParts, Body = received.Body with { Readings = sent.Body.Readings } });
    }

    [Fact]
    public async Task A_refusal_is_a_normal_answer()
    {
        var answer = await host.SendAsync(_report, Messages.Reported("rejected"));

        Assert.Equal(new RelayAnswer(200, "application/json", null, """{"result":"rejected","code":"no_device"}"""), answer);
    }

    [Fact]
    public async Task A_reused_key_is_422_without_the_stored_type()
    {
        var answer = await host.SendAsync(_report, Messages.Reported("key reused"));

        Assert.Equal(422, answer.Status);
        Assert.Equal(("key-reused", "The message's Id was already used for another request."), answer.Problem());
        Assert.DoesNotContain("Secret", answer.Body, StringComparison.Ordinal);
    }

    [Fact]
    public async Task An_answer_of_its_own_is_the_body()
    {
        var sent = Messages.Reported();

        var answer = await host.SendAsync("/internal/doors/last-reading", sent);

        Assert.Equal(200, answer.Status);
        Assert.Equal(sent.Body.Readings[^1], JsonSerializer.Deserialize<DoorReading>(answer.Body, WireJson.StrictForSamples));
    }

    [Fact]
    public async Task A_bad_header_is_400_by_its_name()
    {
        var sent = Messages.Reported();

        var answer = await host.SendAsync(_report, sent, headers => headers.Remove(UbiHeaders.Actor));

        Assert.Equal(400, answer.Status);
        Assert.Equal(("malformed-message", $"The message's envelope is refused: {UbiHeaders.Actor} is missing."), answer.Problem());
        Assert.Null(host.Received.Of(sent.Body.DeviceId));
    }

    [Theory]
    [InlineData("not json", "The body is not DoorReported's JSON.")]
    [InlineData("", "The body is not DoorReported's JSON.")]
    [InlineData("""{"deviceId":"no-guid"}""", "The body is not DoorReported's JSON.")]
    [InlineData("null", "The body is null, not DoorReported's JSON.")]
    [InlineData("{}", "DoorReported has no key of its grain.")]
    public async Task A_bad_body_is_400_and_the_answer_quotes_none_of_it(string body, string detail)
    {
        var answer = await host.SendAsync(_report, Messages.Reported(), body);

        Assert.Equal(400, answer.Status);
        Assert.Equal(("malformed-message", detail), answer.Problem());
    }

    [Fact]
    public async Task A_transient_failure_is_503_and_its_text_stays_in_the_log()
    {
        var answer = await host.SendAsync(_report, Messages.Reported("transient"));

        Assert.Equal((503, "5"), (answer.Status, answer.RetryAfter));
        Assert.Equal(("temporarily-unavailable", "The handling did not end."), answer.Problem());
        Assert.DoesNotContain("secret", answer.Body, StringComparison.Ordinal);
        var line = Assert.Single(host.Log.Of(4502, "doors"));
        Assert.Equal((LogLevel.Warning, typeof(TransientHandlingException)), (line.Level, line.Exception?.GetType()));
    }

    /// <summary>A grain's own <see cref="JsonException"/> is our bug, not the caller's.</summary>
    [Fact]
    public async Task Any_other_failure_is_500_and_its_text_stays_in_the_log()
    {
        var answer = await host.SendAsync(_report, Messages.Reported("a bug"));

        Assert.Equal((500, null), (answer.Status, answer.RetryAfter));
        Assert.Equal(("unexpected", "The handling failed."), answer.Problem());
        Assert.DoesNotContain("secret", answer.Body, StringComparison.Ordinal);
        var line = Assert.Single(host.Log.Of(4503, "doors"));
        Assert.Equal((LogLevel.Error, typeof(JsonException)), (line.Level, line.Exception?.GetType()));
    }

    [Fact]
    public async Task At_a_closed_gate_the_grain_is_not_touched()
    {
        var sent = Messages.Reported();

        var answer = await host.SendAsync("/internal/windows/report", sent);

        Assert.Equal((503, "2"), (answer.Status, answer.RetryAfter));
        Assert.Equal(("temporarily-unavailable", "The capability is being handed over."), answer.Problem());
        Assert.Null(host.Received.Of(sent.Body.DeviceId));
        Assert.Equal(LogLevel.Information, Assert.Single(host.Log.Of(4500, sent.Id.Value.ToString())).Level);
    }

    [Fact]
    public async Task A_bad_message_is_400_also_at_a_closed_gate()
    {
        var answer = await host.SendAsync("/internal/windows/report", Messages.Reported(), "{}");

        Assert.Equal(400, answer.Status);
    }

    [Theory]
    [InlineData("/internal")]
    [InlineData("/internal/doors")]
    [InlineData("/internal/doors/v2.report")]
    public async Task An_internal_route_this_version_does_not_know_is_503(string path)
    {
        var answer = await host.SendAsync(path, Messages.Reported());

        Assert.Equal((503, "5"), (answer.Status, answer.RetryAfter));
        Assert.Equal(("temporarily-unavailable", "This version does not know the route."), answer.Problem());
        Assert.Equal(LogLevel.Warning, Assert.Single(host.Log.Of(4504, $"to {path}, ")).Level);
    }

    [Theory]
    [InlineData("/doors/report")]
    [InlineData("/internals")]
    public async Task A_route_outside_the_group_is_404(string path) =>
        Assert.Equal(404, (await host.SendAsync(path, Messages.Reported())).Status);
}
