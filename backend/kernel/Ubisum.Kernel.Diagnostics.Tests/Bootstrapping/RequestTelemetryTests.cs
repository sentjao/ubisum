using System.Diagnostics;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Hosting;
using Microsoft.Extensions.DependencyInjection;
using OpenTelemetry.Trace;

namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>The incoming requests' spans, without the platform's probes (Kernel spec 8.2, 10.4 item 7), over HTTP.</summary>
[Collection(TelemetryCollection.Name)]
public sealed class RequestTelemetryTests
{
    [Fact]
    public async Task Every_request_is_recorded_but_the_probes()
    {
        var spans = new RecordedSpans();
        await using var app = WebHost(spans);
        app.MapGet("/{**path}", () => "Healthy");
        await app.StartAsync(TestContext.Current.CancellationToken);

        await AskAsync(app, ProbePaths.Ready, ProbePaths.Alive, "/READY", "/device/v1/hello", "/ready/more", "/");
        await app.StopAsync(TestContext.Current.CancellationToken);  // a request's span ends after its answer is sent

        Assert.Equal(["/device/v1/hello", "/ready/more", "/"], spans.Ended.Select(PathOf));
        Assert.All(spans.Ended, span => Assert.Equal(ActivityKind.Server, span.Kind));
    }

    [Fact]
    public async Task An_inputs_span_is_a_child_of_its_requests() // 8.2 item 2
    {
        var spans = new RecordedSpans();
        await using var app = WebHost(spans);
        app.MapGet("/", () =>
        {
            using var handling = KernelTelemetry.StartHandling("device-connectivity", Samples.Input);
            return "handled";
        });
        await app.StartAsync(TestContext.Current.CancellationToken);

        await AskAsync(app, "/");
        await app.StopAsync(TestContext.Current.CancellationToken);

        var request = Assert.Single(spans.Ended, span => span.Kind == ActivityKind.Server);
        var handling = Assert.Single(spans.Ended, span => span.Source.Name == KernelTelemetry.SourceName);
        Assert.Equal(request.SpanId, handling.ParentSpanId);
        Assert.Equal(request.TraceId, handling.TraceId);
    }

    /// <summary>A web host with nothing but Kestrel, the routing and the Kernel's telemetry, on a free port.</summary>
    private static WebApplication WebHost(RecordedSpans spans)
    {
        var builder = WebApplication.CreateEmptyBuilder(new WebApplicationOptions());
        builder.WebHost.UseKestrelCore().UseUrls("http://127.0.0.1:0");
        builder.Services.AddRoutingCore();
        builder.AddKernelTelemetry();
        builder.Services.ConfigureOpenTelemetryTracerProvider(tracing => tracing.AddProcessor(spans));
        return builder.Build();
    }

    private static async Task AskAsync(WebApplication app, params string[] paths)
    {
        using var client = new HttpClient { BaseAddress = new Uri(app.Urls.Single()) };
        foreach (var path in paths)
            await client.GetStringAsync(new Uri(path, UriKind.Relative), TestContext.Current.CancellationToken);
    }

    private static string? PathOf(Activity span) =>
        span.GetTagItem("url.path") as string;
}
