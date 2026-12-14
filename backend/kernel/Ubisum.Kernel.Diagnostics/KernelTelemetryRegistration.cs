using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.Configuration.Memory;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using OpenTelemetry;
using OpenTelemetry.Trace;

namespace Ubisum.Kernel.Diagnostics;

/// <summary>
/// OpenTelemetry's registration for a host (Kernel spec 8): a package's registration method, 1.7's composition-root
/// exception. The host adds its libraries' instrumentation itself (ASP.NET Core, HttpClient, Orleans, Wolverine).
/// </summary>
public static class KernelTelemetryRegistration
{
    /// <summary>The OTLP exporter's address; Aspire sets it. Without it nothing is exported.</summary>
    public const string OtlpEndpointSetting = "OTEL_EXPORTER_OTLP_ENDPOINT";

    /// <summary>
    /// The default levels (8.3 item 2): ours at <c>Information</c>, the libraries' at <c>Warning</c>, the host's life
    /// cycle at <c>Information</c>. The first configuration source, so <c>appsettings</c> and the environment override them.
    /// </summary>
    public static IReadOnlyDictionary<string, string?> DefaultLevels { get; } = new Dictionary<string, string?>
    {
        ["Logging:LogLevel:Default"] = nameof(LogLevel.Warning),
        ["Logging:LogLevel:Ubisum"] = nameof(LogLevel.Information),
        ["Logging:LogLevel:Microsoft.Hosting.Lifetime"] = nameof(LogLevel.Information),
    };

    /// <summary>
    /// Tracing with the Kernel's source, logs through OpenTelemetry without scopes (8.2 item 4), the default levels, and
    /// the OTLP exporter when <see cref="OtlpEndpointSetting"/> is set.
    /// </summary>
    public static TBuilder AddKernelTelemetry<TBuilder>(this TBuilder builder) where TBuilder : IHostApplicationBuilder
    {
        ArgumentNullException.ThrowIfNull(builder);

        builder.Configuration.Sources.Insert(0, new MemoryConfigurationSource { InitialData = DefaultLevels });

        builder.Logging.AddOpenTelemetry(logs =>
        {
            logs.IncludeScopes = false;
            logs.IncludeFormattedMessage = true;
        });

        var telemetry = builder.Services.AddOpenTelemetry()
            .WithTracing(tracing => tracing.AddSource(KernelTelemetry.SourceName));

        if (!string.IsNullOrWhiteSpace(builder.Configuration[OtlpEndpointSetting]))
            telemetry.UseOtlpExporter();

        return builder;
    }
}
