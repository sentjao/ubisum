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
/// the gate closed at start, and the runner's gate check before every business handler (<see cref="GateCheck"/>):
/// a message that reaches a closed gate waits there, and its handler runs once the gate opens.
/// </summary>
public static class SpikeHost
{
    /// <summary>The capability's business queue.</summary>
    public static readonly Uri Incidents = new("local://incidents");

    /// <param name="pauseQueuesAtStart">
    /// False only in a scenario that forces the start's window: the gate closed, its queue left accepting.
    /// </param>
    /// <param name="executionTimeout">Wolverine's handler execution timeout, when a scenario shortens its 60 s.</param>
    public static IHost Build(
        string connectionString,
        string schema,
        string node,
        ILoggerProvider? logs = null,
        bool pauseQueuesAtStart = true,
        TimeSpan? executionTimeout = null)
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
            if (executionTimeout is { } timeout)
            {
                options.DefaultExecutionTimeout = timeout;
            }

            options.Discovery.DisableConventionalDiscovery().IncludeType(typeof(PingHandler));
            options.LocalQueue("incidents").UseDurableInbox();
            options.PublishMessage<Ping>().ToLocalQueue("incidents");
            options.PublishMessage<SlowPing>().ToLocalQueue("incidents");

            // The runner's gate check: before every business handler - not before Wolverine's own (agent commands).
            options.Policies.AddMiddleware(typeof(GateCheck), chain => chain.MessageType.Assembly == typeof(Ping).Assembly);
        });

        // After UseWolverine: its runtime starts first, then the gate closes, then whatever comes later.
        builder.Services.AddSingleton(provider => new ListenerGate(provider.GetRequiredService<IWolverineRuntime>(), [Incidents]));
        if (pauseQueuesAtStart)
        {
            builder.Services.AddHostedService<GateClosedAtStart>();
        }

        return builder.Build();
    }
}
