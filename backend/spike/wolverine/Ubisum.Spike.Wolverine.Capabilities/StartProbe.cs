using System.Collections.Concurrent;
using System.Diagnostics;
using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;
using Wolverine.Marten.Publishing;
using Wolverine.Runtime;
using Wolverine.Configuration;
using Wolverine.Persistence;
using Wolverine.Runtime.Handlers;
using JasperFx;
using JasperFx.CodeGeneration;

namespace Ubisum.Spike.Wolverine.Capabilities;

/// <summary>
/// The start probe (Kernel spec 4.7 item 9; BE-12; spike 59, step 2): a message with no business effect, one per start
/// and capability, sent through the capability's outbox in its own database to a bus queue that carries only probes, and
/// taken by the Kernel's handler of whichever process listens there - its receipt a row in the capability's database.
/// The gate does not hold it: its listener is on the infrastructure allowlist and runs only during the process's start.
/// </summary>
public interface IStartProbe
{
    Guid Id { get; }
}

/// <summary>
/// The Kernel's one probe type, closed per capability by its marker (the author, 02.12: "the data we're sending is the
/// same … the types will be but the markers"): <c>StartProbe&lt;IncidentCapability&gt;</c> and
/// <c>StartProbe&lt;EvidenceCapability&gt;</c> are two message types for Wolverine - each its own route (its capability's
/// probe queue) and its own handler chain (bound to its capability's store by <see cref="StartProbeStorePolicy"/>) -
/// with nothing written by a capability.
/// </summary>
public sealed record StartProbe<TCapability>(Guid Id) : IStartProbe;

/// <summary>The Kernel's probe handler, one generic class, closed per capability.</summary>
public static class StartProbeHandler<TCapability>
{
    public static void Handle(StartProbe<TCapability> probe, IDocumentSession session, HandledProbes handled) =>
        StartProbeReceipt.Record(probe, session, handled);
}

/// <summary>
/// Binds each closed probe's handler chain to its capability's store - the Kernel's own chain policy, from the
/// capabilities it registers (capability marker → store marker), with Wolverine's public <c>UseAncillaryStorage</c>.
/// </summary>
public sealed class StartProbeStorePolicy(IReadOnlyDictionary<Type, Type> storeOfCapability) : IChainPolicy
{
    public void Apply(IReadOnlyList<IChain> chains, GenerationRules rules, IServiceContainer container)
    {
        foreach (var chain in chains.OfType<HandlerChain>())
        {
            if (chain.MessageType.IsGenericType
                && chain.MessageType.GetGenericTypeDefinition() == typeof(StartProbe<>)
                && storeOfCapability.TryGetValue(chain.MessageType.GetGenericArguments()[0], out var store))
            {
                chain.UseAncillaryStorage(store, container);
            }
        }
    }
}

/// <summary>The probes this host's handlers took - whoever sent them (printed by the scenarios).</summary>
public sealed class HandledProbes
{
    private readonly ConcurrentQueue<Guid> _ids = new();

    public IReadOnlyList<Guid> Ids => [.. _ids];

    public void Add(Guid id) => _ids.Enqueue(id);
}

/// <summary>
/// The Kernel's handler of a probe, shared by every capability's (one per capability in the spike, in the capability's
/// namespace, so that Wolverine binds it to the capability's store): the receipt inserted in the capability's database,
/// in the handler's transaction - <c>ON CONFLICT DO NOTHING</c>, so a second delivery (at least once) succeeds quietly.
/// </summary>
public static class StartProbeReceipt
{
    public const string Insert =
        "INSERT INTO kernel.kernel_start_probes (probe_id) VALUES (?) ON CONFLICT (probe_id) DO NOTHING";

    public static void Record(IStartProbe probe, IDocumentSession session, HandledProbes handled)
    {
        session.QueueSqlCommand(Insert, probe.Id);
        handled.Add(probe.Id);
    }
}

/// <summary>
/// One capability's probe at this start: its readiness flag (a stand-in for <c>/ready</c>'s), the time it took, and the
/// probe's own ID.
/// </summary>
public sealed class ProbeReadiness(string capability, Guid id)
{
    private readonly TaskCompletionSource<TimeSpan?> _done = new(TaskCreationOptions.RunContinuationsAsynchronously);

    public string Capability => capability;

    public Guid Id => id;

    /// <summary>The time from the send to the receipt seen; null - not within the window.</summary>
    public Task<TimeSpan?> Done => _done.Task;

    public void Ready(TimeSpan took) => _done.TrySetResult(took);

    public void NotReady() => _done.TrySetResult(null);
}

/// <summary>
/// Each capability's probe at the process's start, after the gates have closed (registered after
/// <c>GateClosedAtStart</c>): sent through the capability's outbox, its receipt polled every 200 ms by primary key within
/// the window, then deleted; then the probe queue's listener paused - it runs only during the process's own start. Runs in
/// the background: the host starts, and is ready per capability when its probe has come back.
/// </summary>
public sealed class StartProbes(
    IServiceProvider services,
    IWolverineRuntime runtime,
    CapabilitiesHost.Databases databases,
    CapabilitiesHost.ServiceBus bus,
    TimeSpan window,
    ILogger<StartProbes> logger) : IHostedService
{
    public const string Table =
        "CREATE SCHEMA IF NOT EXISTS kernel; CREATE TABLE IF NOT EXISTS kernel.kernel_start_probes (probe_id uuid PRIMARY KEY, handled_at timestamptz NOT NULL DEFAULT now())";

    private static readonly TimeSpan Poll = TimeSpan.FromMilliseconds(200);

    public ProbeReadiness Incident { get; } = new("incident", Guid.NewGuid());

    public ProbeReadiness Evidence { get; } = new("evidence", Guid.NewGuid());

    public Task StartAsync(CancellationToken cancellationToken)
    {
        _ = Task.Run(() => ProbeAsync(Incident, SendThroughTheOutboxAsync<IIncidentStore>, databases.Incident, new StartProbe<IncidentCapability>(Incident.Id), bus.ProbeQueue(Incident.Capability)));
        _ = Task.Run(() => ProbeAsync(Evidence, SendThroughTheOutboxAsync<IEvidenceStore>, databases.Evidence, new StartProbe<EvidenceCapability>(Evidence.Id), bus.ProbeQueue(Evidence.Capability)));
        return Task.CompletedTask;
    }

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    private async Task ProbeAsync(ProbeReadiness readiness, Func<IStartProbe, Task> send, string database, IStartProbe probe, Uri queue)
    {
        try
        {
            await ExecuteAsync(database, Table);
            var sent = Stopwatch.StartNew();
            await send(probe);
            if (await ReceiptSeenAsync(database, probe.Id, window))
            {
                readiness.Ready(sent.Elapsed);
                await ExecuteAsync(database, $"DELETE FROM kernel.kernel_start_probes WHERE probe_id = '{probe.Id}'");
                logger.LogInformation("{Capability}: the start probe came back in {Ms} ms - ready", readiness.Capability, sent.ElapsedMilliseconds);
            }
            else
            {
                readiness.NotReady();
                logger.LogCritical("{Capability}: the start probe {Id} did not come back within {Window} - not ready", readiness.Capability, probe.Id, window);
            }
        }
        catch (Exception exception)
        {
            readiness.NotReady();
            logger.LogCritical(exception, "{Capability}: the start probe failed - not ready", readiness.Capability);
        }
        finally
        {
            var circuit = runtime.Endpoints.FindListenerCircuit(queue);
            if (circuit is not null)
            {
                await circuit.PauseAsync(Timeout.InfiniteTimeSpan);
            }
        }
    }

    /// <summary>
    /// The capability's outbox, as Wolverine opens it for an ancillary store: its <c>OutboxedSessionFactory&lt;T&gt;</c>
    /// enrols the message context in a session of the capability's store and points the context at that store's message
    /// tables (shown 02.12: Wolverine's <c>MartenOutbox</c> on such a session writes into the main store's schema - in
    /// the capability's database, where it does not exist).
    /// </summary>
    private async Task SendThroughTheOutboxAsync<TStore>(IStartProbe probe)
        where TStore : IDocumentStore
    {
        var context = new MessageContext(runtime);
        await using var session = services.GetRequiredService<OutboxedSessionFactory<TStore>>().OpenSession(context);
        await context.SendAsync(probe);
        await session.SaveChangesAsync();
    }

    private static async Task<bool> ReceiptSeenAsync(string database, Guid id, TimeSpan window)
    {
        var deadline = Stopwatch.StartNew();
        await using var connection = new NpgsqlConnection(database);
        await connection.OpenAsync();
        await using var command = new NpgsqlCommand("SELECT 1 FROM kernel.kernel_start_probes WHERE probe_id = @id", connection);
        command.Parameters.AddWithValue("id", id);
        while (deadline.Elapsed < window)
        {
            if (await command.ExecuteScalarAsync() is not null)
            {
                return true;
            }

            await Task.Delay(Poll);
        }

        return false;
    }

    private static async Task ExecuteAsync(string database, string sql)
    {
        await using var connection = new NpgsqlConnection(database);
        await connection.OpenAsync();
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync();
    }
}
