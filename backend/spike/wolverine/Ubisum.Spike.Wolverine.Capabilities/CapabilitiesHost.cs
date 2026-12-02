using JasperFx.CodeGeneration;
using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;
using Wolverine.AzureServiceBus;
using Wolverine.ErrorHandling;
using Wolverine.Marten;
using Wolverine.Postgresql;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine.Capabilities;

/// <summary>
/// Spike 58, step 3 - several capabilities in one process, each with its own database (Kernel spec chapter 5, point 4;
/// HLD 9.1): Incident (X) and Evidence (Y), each a Marten separate store joined to Wolverine as an ancillary store, so
/// that each one's documents, inbox, outbox, scheduled messages and dead letters live in its own database; each with its
/// own durable local business queue and its own gate, closed at start and opened by its own lease. Wolverine's main
/// store - the nodes, the leader, the agents' assignment - in a database of the host's own.
/// </summary>
public static class CapabilitiesHost
{
    public static readonly Uri IncidentQueue = new("local://incident");

    /// <summary>Wolverine's service name of the host - in the names of its own queues on the bus.</summary>
    public const string ServiceName = "ubisum-spike-capabilities";


    /// <summary>Evidence's subscription to <see cref="EvidenceRequested"/>'s topic - a subscription per receiving capability.</summary>
    public const string EvidenceSubscription = "evidence";

    /// <summary>
    /// The route between the capabilities: Azure Service Bus from the POC (HLD 8.2; the author, 30.11) - here its
    /// emulator, with its two connection strings (messaging and management) and the topic of
    /// <see cref="EvidenceRequested"/> (a topic per message type; one per scenario, so that scenarios share no
    /// subscription).
    /// </summary>
    public sealed record ServiceBus(string ConnectionString, string ManagementConnectionString, string EvidenceRequestedTopic)
    {
        /// <summary>The emulator (its connection string says so), or a real namespace.</summary>
        public bool IsEmulator => ConnectionString.Contains("UseDevelopmentEmulator=true", StringComparison.OrdinalIgnoreCase);

        /// <summary>Evidence's business listener: its subscription.</summary>
        public Uri EvidenceSubscriptionQueue => AzureServiceBusEndpointUri.Subscription(EvidenceRequestedTopic, EvidenceSubscription);

        /// <summary>
        /// A capability's probe queue (spike 59, step 2): one per capability, carrying only probes - in the spike also one
        /// per scenario (the topic's suffix), so that scenarios on one emulator take no probe of another's databases.
        /// </summary>
        public string ProbeQueueName(string capability) => $"probe-{capability}-{EvidenceRequestedTopic[^8..]}";

        public Uri ProbeQueue(string capability) => AzureServiceBusEndpointUri.Queue(ProbeQueueName(capability));
    }

    /// <summary>Whether this build compiled the pre-generated handler code in (<c>-p:CodegenMode=Static</c>).</summary>
#if STATIC_CODEGEN
    public const bool PreGeneratedCode = true;
#else
    public const bool PreGeneratedCode = false;
#endif

    /// <summary>The databases of one deployment of the host: Wolverine's main store and one per capability.</summary>
    public sealed record Databases(string Host, string Incident, string Evidence)
    {
        /// <summary>The databases on one server, named after a prefix: <c>&lt;prefix&gt;_host</c>, <c>_incident</c>, <c>_evidence</c>.</summary>
        public static Databases On(string server, string prefix) => new(
            Database(server, $"{prefix}_host"), Database(server, $"{prefix}_incident"), Database(server, $"{prefix}_evidence"));

        private static string Database(string server, string database) =>
            new NpgsqlConnectionStringBuilder(server) { Database = database }.ConnectionString;
    }

    /// <summary>
    /// How long a subscription's listener waits for a message in one receive (Wolverine's default 5 s): a receive returns
    /// as soon as a message arrives, so the wait costs no latency; an idle listener then makes about 43 K receive
    /// operations a month instead of about 0.5 M (Kernel spec 4.7 item 5; the author, 30.11: "each 60 seconds is all right").
    /// </summary>
    public static readonly TimeSpan ReceiveWait = TimeSpan.FromSeconds(60);

    /// <summary>Evidence's business queue: its Azure Service Bus subscription, or step 3's durable local queue.</summary>

    /// <param name="commitHold">Incident's hold around its commit (<see cref="CommitHold"/>); disarmed if not given.</param>
    /// <param name="staleNodeTimeout">
    /// Wolverine's <c>StaleNodeTimeout</c>: a node silent this long (and for two of the leader's health checks, 10 s
    /// apart) is ejected - its inbox and outbox rows released to any node, its agents reassigned. Null - Wolverine's
    /// default, 1 min (spike 58, item (1)).
    /// </param>
    /// <param name="evidenceRules">Evidence's code: with the poison bug (the default) or fixed (spike 58, item (3)).</param>
    /// <param name="bufferedEvidenceListener">Evidence's subscription listener buffered - only to show that the start then fails.</param>
    /// <param name="probeWindow">
    /// The start probe's window (spike 59, step 2): null - no start probe (spike 58's scenarios, unchanged).
    /// </param>
    /// <param name="withoutProbeListener">A capability whose probe queue nobody serves - only to show it is never ready.</param>
    /// <param name="conventionalLocalRouting">
    /// Wolverine's local routing convention left on - only to show that the start then fails (spike 59, step 1).
    /// </param>
    public static IHost Build(
        Databases databases,
        CapabilityLogs logs,
        ServiceBus bus,
        ILoggerProvider? logProvider = null,
        CommitHold? commitHold = null,
        TimeSpan? staleNodeTimeout = null,
        EvidenceRules? evidenceRules = null,
        bool conventionalLocalRouting = false,
        bool bufferedEvidenceListener = false,
        TimeSpan? probeWindow = null,
        string? withoutProbeListener = null,
        LogLevel minimumLogLevel = LogLevel.Information)
    {
        var builder = Host.CreateApplicationBuilder();
        builder.Logging.ClearProviders();
        builder.Logging.SetMinimumLevel(minimumLogLevel);
        if (logProvider is not null)
        {
            builder.Logging.AddProvider(logProvider);
        }

        var codeMode = PreGeneratedCode ? TypeLoadMode.Static : TypeLoadMode.Dynamic;
        builder.Services.AddSingleton(logs);
        builder.Services.AddSingleton(evidenceRules ?? EvidenceRules.WithTheBug);
        builder.Services.AddSingleton<HandledProbes>();

        // Each capability's own store: Marten's separate store under the capability's marker, joined to Wolverine.
        builder.Services.AddMartenStore<IIncidentStore>((StoreOptions options) =>
            {
                options.Connection(databases.Incident);
                options.DatabaseSchemaName = "incident";
                options.Schema.For<IncidentRecord>();
                options.Listeners.Add(commitHold ?? CommitHold.Disarmed);
            })
            .IntegrateWithWolverine();
        builder.Services.AddMartenStore<IEvidenceStore>((StoreOptions options) =>
            {
                options.Connection(databases.Evidence);
                options.DatabaseSchemaName = "evidence";
                options.Schema.For<EvidenceRecord>();
            })
            .IntegrateWithWolverine();

        builder.UseWolverine(options =>
        {
            options.ServiceName = ServiceName;
            // Explicit: Wolverine pins the first host's application assembly for the whole process (GH-3521), and in
            // TypeLoadMode.Static its pre-generated types and handler registry are looked up in that assembly.
            options.ApplicationAssembly = typeof(CapabilitiesHost).Assembly;
            options.PersistMessagesWithPostgresql(databases.Host, "wolverine");
            options.Durability.Mode = DurabilityMode.Balanced;
            if (staleNodeTimeout is not null)
            {
                options.Durability.StaleNodeTimeout = staleNodeTimeout.Value;
            }
            options.CodeGeneration.TypeLoadMode = codeMode;
            options.Discovery.DisableConventionalDiscovery()
                .IncludeType(typeof(IncidentHandler))
                .IncludeType(typeof(EvidenceHandler))
                .IncludeType(typeof(StartProbeHandler<IncidentCapability>))
                .IncludeType(typeof(StartProbeHandler<EvidenceCapability>));

            // Which store each capability's handlers use: by the capability's namespace (one assembly in the spike; the
            // Kernel's would be by the capability's assembly).
            options.Policies.UseAncillaryStorageFromNamespace(
                typeof(IIncidentStore), typeof(IncidentCapability).Namespace!);
            options.Policies.UseAncillaryStorageFromNamespace(
                typeof(IEvidenceStore), typeof(EvidenceCapability).Namespace!);
            // The Kernel's one probe type, closed per capability: each closed chain bound to its capability's store.
            options.Policies.Add(new StartProbeStorePolicy(new Dictionary<Type, Type>
            {
                [typeof(IncidentCapability)] = typeof(IIncidentStore),
                [typeof(EvidenceCapability)] = typeof(IEvidenceStore),
            }));
            options.Policies.AutoApplyTransactions();

            // No buffered local queue per handled message type (Wolverine's local routing convention - shown 02.12 accepting
            // with the gates closed): every listener a business queue held by a gate, or on the infrastructure allowlist.
            if (!conventionalLocalRouting)
            {
                options.Policies.DisableConventionalLocalRouting();
            }

            // A capability's own input (its edge's, queued) - its durable local queue (HLD 8.2).
            options.LocalQueue("incident").UseDurableInbox();
            options.PublishMessage<IncidentReported>().ToLocalQueue("incident");
            RouteXToY(options, bus, bufferedEvidenceListener);
            if (probeWindow is not null)
            {
                // Only with the probe: each probe queue is one entity more on the emulator (its quota), per scenario.
                RouteTheProbes(options, bus, withoutProbeListener);
            }

            // Before every business handler - not before Wolverine's own, nor the start probe's (the allowlist's).
            options.Policies.AddMiddleware(
                typeof(GateCheck),
                chain => chain.MessageType.Assembly == typeof(IncidentReported).Assembly && !chain.MessageType.IsAssignableTo(typeof(IStartProbe)));
            options.Policies.OnException<GateClosedException>()
                .CustomActionIndefinitely(GateCheck.ReturnToTheInboxAsync, "the gate is closed: back to the inbox, unowned");
        });

        // After UseWolverine: its runtime starts first, then the gates close.
        builder.Services.AddSingleton(provider =>
        {
            var runtime = provider.GetRequiredService<IWolverineRuntime>();
            var logger = provider.GetRequiredService<ILogger<ListenerGate>>();
            return new Gates(
            [
                new ListenerGate(runtime, [IncidentQueue], () => runtime.Stores.FindAncillaryStore(typeof(IIncidentStore)), logger),
                new ListenerGate(
                    runtime, [bus.EvidenceSubscriptionQueue], () => runtime.Stores.FindAncillaryStore(typeof(IEvidenceStore)), logger),
            ]);
        });
        builder.Services.AddSingleton(new ListenerAllowlist(
            [.. ListenerAllowlist.Wolverine, .. ListenerAllowlist.AzureServiceBus(ServiceName), ProbeQueuePrefix]));
        builder.Services.AddHostedService<GateClosedAtStart>();
        if (probeWindow is not null)
        {
            builder.Services.AddSingleton(provider => new StartProbes(
                provider,
                provider.GetRequiredService<IWolverineRuntime>(),
                databases,
                bus,
                probeWindow.Value,
                provider.GetRequiredService<ILogger<StartProbes>>()));
            builder.Services.AddHostedService(provider => provider.GetRequiredService<StartProbes>());
        }
        return builder.Build();
    }

    /// <summary>The probe queues' addresses on the allowlist: their listeners run whatever the gate says.</summary>
    public const string ProbeQueuePrefix = "asb://queue/probe-";

    /// <summary>
    /// Each capability's probe through its outbox (durable, in its own database) to its own probe queue, served by a
    /// listener on the allowlist - paused by <see cref="StartProbes"/> once the probe is back.
    /// </summary>
    private static void RouteTheProbes(WolverineOptions options, ServiceBus bus, string? withoutProbeListener)
    {
        options.PublishMessage<StartProbe<IncidentCapability>>().ToAzureServiceBusQueue(bus.ProbeQueueName("incident")).UseDurableOutbox();
        options.PublishMessage<StartProbe<EvidenceCapability>>().ToAzureServiceBusQueue(bus.ProbeQueueName("evidence")).UseDurableOutbox();
        foreach (var capability in new[] { "incident", "evidence" }.Where(capability => capability != withoutProbeListener))
        {
            // Durable on both sides: one endpoint has one mode (shown 02.12 - a buffered listener made the publishing side
            // buffered too, and a probe sent through the outbox to it was never sent); the inbox in the capability's database.
            options.ListenToAzureServiceBusQueue(bus.ProbeQueueName(capability));
        }
    }

    /// <summary>
    /// X → Y through Azure Service Bus - the outbox in X's database (X's transaction), the message type's topic, Y's
    /// subscription, Y's durable listener storing it in Y's inbox (Y's database). Step 3's durable local queue between
    /// capabilities (one row in X's database, written by X's transaction) is gone with the decision of 30.11.
    /// </summary>
    private static void RouteXToY(WolverineOptions options, ServiceBus bus, bool bufferedEvidenceListener)
    {
        var broker = bus.IsEmulator
            ? options.UseAzureServiceBusEmulator(bus.ConnectionString, bus.ManagementConnectionString)
            : options.UseAzureServiceBus(bus.ConnectionString);
        broker.AutoProvision();
        options.PublishMessage<EvidenceRequested>().ToAzureServiceBusTopic(bus.EvidenceRequestedTopic).UseDurableOutbox();
        var evidence = options.ListenToAzureServiceBusSubscription(EvidenceSubscription)
            .FromTopic(bus.EvidenceRequestedTopic)
            .MaximumWaitTime(ReceiveWait);
        if (bufferedEvidenceListener)
        {
            evidence.BufferedInMemory();
        }
        else
        {
            evidence.UseDurableInbox();
        }
    }
}
