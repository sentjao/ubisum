using JasperFx.CodeGeneration;
using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;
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

    public static readonly Uri EvidenceQueue = new("local://evidence");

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

    public static IHost Build(Databases databases, CapabilityLogs logs, ILoggerProvider? logProvider = null)
    {
        var builder = Host.CreateApplicationBuilder();
        builder.Logging.ClearProviders();
        builder.Logging.SetMinimumLevel(LogLevel.Information);
        if (logProvider is not null)
        {
            builder.Logging.AddProvider(logProvider);
        }

        var codeMode = PreGeneratedCode ? TypeLoadMode.Static : TypeLoadMode.Dynamic;
        builder.Services.AddSingleton(logs);

        // Each capability's own store: Marten's separate store under the capability's marker, joined to Wolverine.
        builder.Services.AddMartenStore<IIncidentStore>((StoreOptions options) =>
            {
                options.Connection(databases.Incident);
                options.DatabaseSchemaName = "incident";
                options.Schema.For<IncidentRecord>();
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
            options.ServiceName = "ubisum-spike-capabilities";
            // Explicit: Wolverine pins the first host's application assembly for the whole process (GH-3521), and in
            // TypeLoadMode.Static its pre-generated types and handler registry are looked up in that assembly.
            options.ApplicationAssembly = typeof(CapabilitiesHost).Assembly;
            options.PersistMessagesWithPostgresql(databases.Host, "wolverine");
            options.Durability.Mode = DurabilityMode.Balanced;
            options.CodeGeneration.TypeLoadMode = codeMode;
            options.Discovery.DisableConventionalDiscovery()
                .IncludeType(typeof(IncidentHandler))
                .IncludeType(typeof(EvidenceHandler));

            // Which store each capability's handlers use: by the capability's namespace (one assembly in the spike; the
            // Kernel's would be by the capability's assembly).
            options.Policies.UseAncillaryStorageFromNamespace(
                typeof(IIncidentStore), typeof(IncidentCapability).Namespace!);
            options.Policies.UseAncillaryStorageFromNamespace(
                typeof(IEvidenceStore), typeof(EvidenceCapability).Namespace!);
            options.Policies.AutoApplyTransactions();

            options.LocalQueue("incident").UseDurableInbox();
            options.PublishMessage<IncidentReported>().ToLocalQueue("incident");
            options.LocalQueue("evidence").UseDurableInbox();
            options.PublishMessage<EvidenceRequested>().ToLocalQueue("evidence");

            options.Policies.AddMiddleware(typeof(GateCheck), chain => chain.MessageType.Assembly == typeof(IncidentReported).Assembly);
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
                new ListenerGate(runtime, [IncidentQueue], logger),
                new ListenerGate(runtime, [EvidenceQueue], logger),
            ]);
        });
        builder.Services.AddHostedService<GateClosedAtStart>();
        return builder.Build();
    }
}
