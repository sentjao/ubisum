using System.Diagnostics;
using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Spike.Wolverine.Capabilities;
using Ubisum.Spike.Wolverine.Capabilities.Evidence;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, step 3 - several capabilities in one process, each with its own database (Kernel spec 13.10, 58: "X → Y with
/// Y still Activating → the message waits in Y's queue"; chapter 5, point 4: "several Marten stores in different
/// databases in one host …, one durability agent per database, the connection budget"; whether a generic Kernel marker
/// type works).
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class CapabilityScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly TimeSpan Patience = TimeSpan.FromSeconds(20);
    private static readonly TimeSpan BeyondTheFirstRecovery = TimeSpan.FromSeconds(7);
    private static readonly TimeSpan WithTheLiveOne = TimeSpan.FromMilliseconds(500);

    [Fact]
    public async Task EachCapabilitysMessageWaitsInItsOwnDatabaseWhileItsGateIsClosed()
    {
        var (databases, prefix) = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        using var host = await StartAsync(databases, logs);

        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(1));
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);

        Assert.Empty(logs.Incident.Handled);
        Assert.Equal([("IncidentReported", "Incoming", 0)], await SpikeDatabase.InboxAsync(databases.Incident, "incident"));
        Assert.Empty(await SpikeDatabase.InboxAsync(databases.Evidence, "evidence"));
        Assert.Empty(await SpikeDatabase.InboxAsync(databases.Host, "wolverine"));
        foreach (var (name, connections) in await database.ConnectionsAsync(prefix))
        {
            output.WriteLine($"{name}: {connections} connection(s) open");
        }
    }

    [Fact]
    public async Task XToYWhileYIsActivatingWaitsInXsDatabaseAndIsHandledOnceWhenYsGateOpens()
    {
        var (databases, _) = await NewDatabasesAsync();
        var logs = new CapabilityLogs(TimeProvider.System);
        using var host = await StartAsync(databases, logs);
        var gates = host.Services.GetRequiredService<Gates>();

        await gates.For(CapabilitiesHost.IncidentQueue).OpenAsync();
        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(2));
        await WaitAsync(() => logs.Incident.Handled.Count == 1);
        await Task.Delay(BeyondTheFirstRecovery, CancellationToken.None);

        await DumpAsync(databases, "before Evidence's gate opens");
        Assert.Empty(logs.Evidence.Handled);
        Assert.Equal(1, await SpikeDatabase.CountAsync(databases.Incident, "SELECT count(*) FROM incident.mt_doc_incidentrecord"));
        // Written by Incident's transaction - in Incident's database, beside Incident's own row.
        Assert.Equal(
            [("IncidentReported", "Handled", 0), ("EvidenceRequested", "Incoming", 0)],
            await SpikeDatabase.InboxAsync(databases.Incident, "incident"));
        Assert.Empty(await SpikeDatabase.InboxAsync(databases.Evidence, "evidence"));

        var opened = DateTimeOffset.UtcNow;
        await gates.For(CapabilitiesHost.EvidenceQueue).OpenAsync();
        await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new EvidenceRequested(3));
        await WaitAsync(() => logs.Evidence.Handled.Count == 2);
        var waited = logs.Evidence.Handled.Single(h => h.Number == 2);
        var live = logs.Evidence.Handled.Single(h => h.Number == 3);
        output.WriteLine($"Evidence's gate opened -> the waiting EvidenceRequested handled after {(waited.At - opened).TotalMilliseconds:0} ms (attempt {waited.Attempt}), the live one after {(live.At - opened).TotalMilliseconds:0} ms");
        Assert.True(waited.At <= live.At + WithTheLiveOne, $"the waiting one {(waited.At - live.At).TotalMilliseconds:0} ms after the live one");
        Assert.Equal(1, waited.Attempt);

        await Task.Delay(TimeSpan.FromSeconds(12), CancellationToken.None);
        await DumpAsync(databases, "12 s after");
        Assert.Equal([2, 3], logs.Evidence.Handled.Select(h => h.Number).Order());
        Assert.Single(logs.Incident.Handled);
        Assert.Equal(2, await SpikeDatabase.CountAsync(databases.Evidence, "SELECT count(*) FROM evidence.mt_doc_evidencerecord"));
        Assert.DoesNotContain(await SpikeDatabase.InboxAsync(databases.Incident, "incident"), row => row.Status != "Handled");
    }

    private async Task DumpAsync(CapabilitiesHost.Databases databases, string when)
    {
        foreach (var (name, connection, schema) in new[] { ("host", databases.Host, "wolverine"), ("incident", databases.Incident, "incident"), ("evidence", databases.Evidence, "evidence") })
        {
            output.WriteLine($"{when}: {name} inbox [{string.Join(", ", await SpikeDatabase.InboxAsync(connection, schema))}], outgoing {await SpikeDatabase.CountAsync(connection, $"SELECT count(*) FROM {schema}.wolverine_outgoing_envelopes")}, dead letters {await SpikeDatabase.CountAsync(connection, $"SELECT count(*) FROM {schema}.wolverine_dead_letters")}");
        }
    }

    /// <summary>
    /// The Kernel's generic marker for two capabilities' stores - Marten 9.58.0 refuses the second (its class per marker
    /// is named after <c>Type.Name</c>, the same <c>ICapabilityStore`1</c> for both). The day this scenario fails,
    /// Marten accepts it and the generic marker can be the Kernel's alone.
    /// </summary>
    [Fact]
    public void TheKernelsGenericMarkerForASecondCapabilitysStoreIsRefusedByMarten()
    {
        var services = new ServiceCollection();
        services.AddLogging();
        var databases = CapabilitiesHost.Databases.On(database.ConnectionString, "generic");
        services.AddMartenStore<ICapabilityStore<GenericFirst>>((StoreOptions options) => options.Connection(databases.Incident));
        services.AddMartenStore<ICapabilityStore<GenericSecond>>((StoreOptions options) => options.Connection(databases.Evidence));
        using var provider = services.BuildServiceProvider();

        Assert.NotNull(provider.GetRequiredService<ICapabilityStore<GenericFirst>>());
        var refused = Assert.Throws<ArgumentException>(() => provider.GetRequiredService<ICapabilityStore<GenericSecond>>());
        output.WriteLine($"the second store refused: {refused.Message}");
        Assert.Contains("Duplicate type name", refused.Message);
    }

    public sealed class GenericFirst;

    public sealed class GenericSecond;

    private async Task<(CapabilitiesHost.Databases Databases, string Prefix)> NewDatabasesAsync()
    {
        var prefix = await database.NewDatabasesAsync();
        return (CapabilitiesHost.Databases.On(database.ConnectionString, prefix), prefix);
    }

    private async Task<IHost> StartAsync(CapabilitiesHost.Databases databases, CapabilityLogs logs)
    {
        var started = Stopwatch.StartNew();
        var host = CapabilitiesHost.Build(databases, logs);
        await host.StartAsync(CancellationToken.None);
        output.WriteLine($"the host of two capabilities started in {started.ElapsedMilliseconds} ms");
        return host;
    }

    private static async Task WaitAsync(Func<bool> condition, TimeSpan? patience = null)
    {
        var deadline = DateTimeOffset.UtcNow + (patience ?? Patience);
        while (!condition())
        {
            Assert.True(DateTimeOffset.UtcNow < deadline, "not in time");
            await Task.Delay(TimeSpan.FromMilliseconds(20), CancellationToken.None);
        }
    }
}
