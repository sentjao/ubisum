using System.Net.Http.Headers;
using System.Text;
using System.Text.Json;
using Microsoft.AspNetCore.Builder;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Edge;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>
/// One web host for every answer, called over HTTP as the Gateway calls the Core: <see cref="Doors"/> with its gate open
/// and <see cref="Windows"/> with its gate closed.
/// </summary>
public sealed class RelayHost : IAsyncLifetime
{
    private readonly ListLoggerProvider _log = new();
    private readonly HttpClient _caller = new();
    private readonly WebApplication _app;

    public RelayHost()
    {
        var builder = WebHosts.Builder().With<Doors>().With<Windows>().WithoutLeases();
        builder.Services.AddSingleton<ReceivedMessages>();
        builder.Logging.AddProvider(_log);
        _app = builder.Build();
        _app.MapKernelRelays();
    }

    public ReceivedMessages Received => _app.Services.GetRequiredService<ReceivedMessages>();

    internal ListLoggerProvider Log => _log;

    public async ValueTask InitializeAsync()
    {
        await _app.StartAsync(TestContext.Current.CancellationToken);
        var gate = (CapabilityAdmission)_app.Services.GetRequiredService<ICapabilityAdmission<IDoorsStore>>();
        gate.Open(CancellationToken.None);
    }

    public async ValueTask DisposeAsync()
    {
        _caller.Dispose();
        await _app.StopAsync(CancellationToken.None);
        await _app.DisposeAsync();
    }

    /// <summary>The message sent as the Kernel's client sends one; <paramref name="change"/> spoils the request.</summary>
    internal Task<RelayAnswer> SendAsync(string path, Message<DoorReported> message, Action<HttpRequestHeaders>? change = null) =>
        SendAsync(path, message, JsonSerializer.Serialize(message.Body, WireJson.Options), change);

    /// <summary>The same with a body of the test's own.</summary>
    internal async Task<RelayAnswer> SendAsync(string path, Message message, string body, Action<HttpRequestHeaders>? change = null)
    {
        using var request = new HttpRequestMessage(HttpMethod.Post, new Uri(_app.Urls.Single() + path));
        request.Content = new StringContent(body, Encoding.UTF8, "application/json");
        request.Headers.SetEnvelope(message, contractVersion: 1);
        change?.Invoke(request.Headers);
        using var response = await _caller.SendAsync(request, TestContext.Current.CancellationToken);
        return new RelayAnswer(
            (int)response.StatusCode,
            response.Content.Headers.ContentType?.MediaType,
            response.Headers.RetryAfter?.ToString(),
            await response.Content.ReadAsStringAsync(TestContext.Current.CancellationToken));
    }
}

/// <summary>What the caller was answered.</summary>
internal sealed record RelayAnswer(int Status, string? MediaType, string? RetryAfter, string Body)
{
    /// <summary>The problem's kind and detail; every problem carries its <c>traceId</c>.</summary>
    public (string? Type, string? Detail) Problem()
    {
        Assert.Equal("application/problem+json", MediaType);
        using var problem = JsonDocument.Parse(Body);
        Assert.Equal(Status, problem.RootElement.GetProperty("status").GetInt32());
        Assert.NotEmpty(problem.RootElement.GetProperty("traceId").GetString()!);
        return (problem.RootElement.GetProperty("type").GetString(), problem.RootElement.GetProperty("detail").GetString());
    }
}
