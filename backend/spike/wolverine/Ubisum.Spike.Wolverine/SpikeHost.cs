using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Wolverine;
using Wolverine.Postgresql;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// One process of the spike's capability (the composition root, 1.7): Wolverine in <c>Balanced</c> mode with its
/// message store in PostgreSQL, one durable local business queue <c>incidents</c>, the handlers registered explicitly,
/// and the gate closed at start.
/// </summary>
public static class SpikeHost
{
    /// <summary>The capability's business queue.</summary>
    public static readonly Uri Incidents = new("local://incidents");

    public static IHost Build(string connectionString, string schema, string node, ILoggerProvider? logs = null)
    {
        var builder = Host.CreateApplicationBuilder();
        builder.Logging.ClearProviders();
        builder.Logging.SetMinimumLevel(LogLevel.Information);
        if (logs is not null)
        {
            builder.Logging.AddProvider(logs);
        }

        builder.Services.AddSingleton(TimeProvider.System);
        builder.Services.AddSingleton(provider => new HandledLog(node, provider.GetRequiredService<TimeProvider>()));
        builder.Services.AddSingleton<SlowHandling>();
        builder.UseWolverine(options =>
        {
            options.ServiceName = "ubisum-spike";
            options.PersistMessagesWithPostgresql(connectionString, schema);
            options.Durability.Mode = DurabilityMode.Balanced;
            options.Discovery.DisableConventionalDiscovery().IncludeType(typeof(PingHandler));
            options.LocalQueue("incidents").UseDurableInbox();
            options.PublishMessage<Ping>().ToLocalQueue("incidents");
            options.PublishMessage<SlowPing>().ToLocalQueue("incidents");
        });

        // After UseWolverine: its runtime starts first, then the gate closes, then whatever comes later.
        builder.Services.AddSingleton(provider => new ListenerGate(provider.GetRequiredService<IWolverineRuntime>(), [Incidents]));
        builder.Services.AddHostedService<GateClosedAtStart>();
        return builder.Build();
    }
}
