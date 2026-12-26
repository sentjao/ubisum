using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// One replica of a generation, put together as the host will put it together: the lease's session, the history, the
/// candidate loop, the activation with the given steps, the capability's lease. Registered at its start.
/// </summary>
internal sealed class TestReplica(LeaseProcess process, OwnGeneration own, IExclusiveMigrationSteps steps) : IAsyncDisposable
{
    public LeaseProcess Process => process;

    public GenerationHistory History { get; } = new(process.Lease);

    public CapabilityLease Lease => new(
        process.Lease,
        new CandidateLoop(process.Lease, History, own.Stamp, process.Log, TimeProvider.System, new Random()),
        new Activation(process.Lease, History, steps, process.Log, TimeProvider.System),
        own.Stamp,
        process.Log,
        TimeProvider.System);

    public static OwnGeneration GenerationOf(GenerationStamp stamp) =>
        new(stamp, $"core--g{stamp}".ToLowerInvariant(), $"core--g{stamp}".ToLowerInvariant(), "1.0.0");

    public static async Task<TestReplica> StartAsync(
        TestCapability capability,
        string name,
        GenerationStamp stamp,
        IExclusiveMigrationSteps steps)
    {
        var own = GenerationOf(stamp);
        var process = await LeaseProcess.OpenAsync(capability, name);
        var replica = new TestReplica(process, own, steps);
        await replica.History.RegisterAsync(own, TestContext.Current.CancellationToken);
        return replica;
    }

    /// <summary>Ends its session from outside, as the reaper or a failover does.</summary>
    public async Task TerminateSessionAsync(TestCapability capability)
    {
        await using var admin = await capability.OpenAsAdminAsync();
        await Sql.ExecuteAsync(admin, $"SELECT pg_catalog.pg_terminate_backend({process.Lease.Backend})");
    }

    public ValueTask DisposeAsync() => process.DisposeAsync();
}
