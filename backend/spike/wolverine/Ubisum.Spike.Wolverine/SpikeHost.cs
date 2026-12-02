using JasperFx.CodeGeneration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Wolverine;
using Wolverine.ErrorHandling;
using Wolverine.Postgresql;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// One process of the spike's capability (the composition root, 1.7): Wolverine in <c>Balanced</c> mode with its
/// message store in PostgreSQL, one durable local business queue <c>incidents</c>, the handlers registered explicitly,
/// the gate closed at start, and the runner's gate check before every business handler (<see cref="GateCheck"/>):
/// a message that reaches a closed gate is not handled and goes back to the inbox, unowned.
/// </summary>
public static class SpikeHost
{
    /// <summary>The capability's business queue.</summary>
    public static readonly Uri Incidents = new("local://incidents");

    /// <summary>
    /// Whether this build compiled the pre-generated handler code in (<c>-p:CodegenMode=Static</c>, after
    /// <c>codegen write</c>): Wolverine then loads it and never compiles at runtime.
    /// </summary>
#if STATIC_CODEGEN
    public const bool PreGeneratedCode = true;
#else
    public const bool PreGeneratedCode = false;
#endif

    /// <param name="pauseQueuesAtStart">
    /// False only in a scenario that forces the start's window: the gate closed, its queue left accepting.
    /// </param>
    /// <param name="holdBeforeTheGate">
    /// True only in a scenario that stops the process between a listener's claim and the gate check: arms the
    /// <see cref="ClaimHold"/>, which every business chain has.
    /// </param>
    /// <param name="mode">
    /// Wolverine's durability mode: <c>Balanced</c>, the POC's; <c>Solo</c> only in spike 58, item (5) - shown, not used.
    /// </param>
    public static IHost Build(
        string connectionString,
        string schema,
        string node,
        ILoggerProvider? logs = null,
        bool pauseQueuesAtStart = true,
        bool holdBeforeTheGate = false,
        DurabilityMode mode = DurabilityMode.Balanced)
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
        builder.Services.AddSingleton(new ClaimHold(holdBeforeTheGate));
        builder.UseWolverine(options =>
        {
            options.ServiceName = "ubisum-spike";
            // Explicit: Wolverine pins the first host's application assembly for the whole process (GH-3521), and in
            // TypeLoadMode.Static its pre-generated types and handler registry are looked up in that assembly.
            options.ApplicationAssembly = typeof(SpikeHost).Assembly;
            options.PersistMessagesWithPostgresql(connectionString, schema);
            options.Durability.Mode = mode;

            // The handlers' code: generated and compiled by Roslyn at its first use (Dynamic) in a local build; loaded
            // from this assembly (Static) in the build that compiled the pre-generated code in (the author, 30.11:
            // "like protobuf and like SVC utils" - generated in CI by "codegen write", never in Git).
            options.CodeGeneration.TypeLoadMode = PreGeneratedCode ? TypeLoadMode.Static : TypeLoadMode.Dynamic;
            options.Discovery.DisableConventionalDiscovery().IncludeType(typeof(PingHandler));
            // No buffered local queue per handled message type (Wolverine's local routing convention): every listener a
            // business queue held by the gate, or on the infrastructure allowlist (spike 59, step 1).
            options.Policies.DisableConventionalLocalRouting();
            options.LocalQueue("incidents").UseDurableInbox();
            options.PublishMessage<Ping>().ToLocalQueue("incidents");
            options.PublishMessage<SlowPing>().ToLocalQueue("incidents");

            // The runner's gate check: before every business handler - not before Wolverine's own (agent commands).
            options.Policies.AddMiddleware(typeof(HoldBeforeTheGate), chain => chain.MessageType.Assembly == typeof(Ping).Assembly);

            options.Policies.AddMiddleware(typeof(GateCheck), chain => chain.MessageType.Assembly == typeof(Ping).Assembly);
            options.Policies.OnException<GateClosedException>()
                .CustomActionIndefinitely(GateCheck.ReturnToTheInboxAsync, "the gate is closed: back to the inbox, unowned");
        });

        // After UseWolverine: its runtime starts first, then the gate closes, then whatever comes later.
        builder.Services.AddSingleton(provider =>
        {
            var runtime = provider.GetRequiredService<IWolverineRuntime>();
            return new ListenerGate(runtime, [Incidents], () => runtime.Stores.Main, provider.GetRequiredService<ILogger<ListenerGate>>());
        });
        builder.Services.AddSingleton(provider => new Gates([provider.GetRequiredService<ListenerGate>()]));
        builder.Services.AddSingleton(new ListenerAllowlist(ListenerAllowlist.Wolverine));
        if (pauseQueuesAtStart)
        {
            builder.Services.AddHostedService<GateClosedAtStart>();
        }

        return builder.Build();
    }
}
