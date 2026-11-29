using System.Runtime.CompilerServices;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// One scenario: an empty generation history, the replicas it starts, the timeline of their reports. At its end
/// the replicas still running are killed and the timeline is printed - to the test's output and to
/// bin/.../timelines/&lt;scenario&gt;.txt, for reading like the runs by hand.
/// </summary>
public sealed class Scene : IAsyncDisposable
{
    /// <summary>The longest a scenario waits for any one report before it fails.</summary>
    public static readonly TimeSpan Patience = TimeSpan.FromSeconds(20);

    private readonly SpikeDatabase _database;
    private readonly ITestOutputHelper _output;
    private readonly string _name;
    private readonly List<ScenarioReplica> _replicas = [];

    private Scene(SpikeDatabase database, ITestOutputHelper output, string name)
    {
        _database = database;
        _output = output;
        _name = name;
    }

    public Timeline Timeline { get; } = new();

    public SpikeDatabase Database => _database;

    public static async Task<Scene> BeginAsync(
        SpikeDatabase database, ITestOutputHelper output, [CallerMemberName] string name = "")
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        await database.ResetHistoryAsync();
        return new Scene(database, output, name);
    }

    /// <summary>Starts one replica in this process, with its own lease connection (as postgres, unless another login is given).</summary>
    public ScenarioReplica Start(
        string name,
        Generation generation,
        int postLeaseStepsSeconds = 1,
        int pauseBeforeSharedTrySeconds = 0,
        Func<ActivationBarrier, CancellationToken, Task>? atBarrier = null,
        FrozenHeartbeat? freeze = null,
        string? connectionString = null,
        string? platformRevision = null)
    {
        var me = generation.Replica(name);
        var options = new ReplicaOptions(
            Me: platformRevision is null ? me : me with { PlatformRevision = platformRevision },
            ConnectionString: connectionString ?? _database.ConnectionString,
            PostLeaseSteps: TimeSpan.FromSeconds(postLeaseStepsSeconds),
            PauseBeforeSharedTry: TimeSpan.FromSeconds(pauseBeforeSharedTrySeconds),
            AtBarrier: atBarrier ?? Activation.NoBarriers,
            BeforeEachHeartbeatCheck: freeze?.Hook);
        var replica = new ScenarioReplica(options, Timeline);
        _replicas.Add(replica);
        return replica;
    }

    public async ValueTask DisposeAsync()
    {
        var timeline = Timeline.Print();
        foreach (var replica in _replicas)
        {
            await replica.DisposeAsync();
        }

        _output.WriteLine(timeline);
        var folder = Path.Combine(AppContext.BaseDirectory, "timelines");
        Directory.CreateDirectory(folder);
        await File.WriteAllTextAsync(Path.Combine(folder, $"{_name}.txt"), timeline, CancellationToken.None);

        // A replica that crashed fails its scenario, even one that waited for nothing more from it; so does a bug
        // a replica reported without a throw (a lock's handle that found no lock to release).
        if (_replicas.FirstOrDefault(replica => replica.Exit.IsFaulted) is { } crashed)
        {
            Assert.Fail($"{crashed.Name} crashed: {crashed.Exit.Exception}\n{timeline}");
        }

        if (Timeline.Reports.FirstOrDefault(report => report.Kind == ReplicaEventKind.Bug) is { } bug)
        {
            Assert.Fail($"{bug.Replica} reported a bug: {bug.Text}\n{timeline}");
        }
    }
}

/// <summary>The bounds a scenario asserts its timings by - generous, so that only a real fault fails them.</summary>
public static class Bounds
{
    /// <summary>A candidate's rounds come every 200-250 ms: a freed lock is taken well within a second.</summary>
    public static readonly TimeSpan Takeover = TimeSpan.FromSeconds(1);

    /// <summary>
    /// A silent holder is reaped once its freshest state_change is older than the threshold, at a candidate's next
    /// round: the threshold, a round, the reaper's wait, a margin (4.11, the reaper).
    /// </summary>
    public static readonly TimeSpan Reaped = Reaper.Silence + TimeSpan.FromSeconds(3);

    /// <summary>A lost lease is noticed at the next check: at most one interval, one check's time-out, a margin.</summary>
    public static readonly TimeSpan LeaseLostNoticed = Heartbeat.Interval + Heartbeat.CheckTimeout + TimeSpan.FromSeconds(1);

    /// <summary>
    /// A server that does not answer is noticed at the next check, when Npgsql gives up: the check's time-out plus
    /// twice the lease's connect time-out (<see cref="ReplicaRun.LeaseConnectTimeout"/>) - at most an interval,
    /// that, a margin.
    /// </summary>
    public static readonly TimeSpan SilentServerNoticed =
        Heartbeat.Interval + Heartbeat.CheckTimeout + (2 * ReplicaRun.LeaseConnectTimeout) + TimeSpan.FromSeconds(2);

    /// <summary>Asserts that the reports were made in the order given.</summary>
    public static void InOrder(params ReplicaEvent[] reports)
    {
        for (var i = 1; i < reports.Length; i++)
        {
            if (reports[i - 1].At > reports[i].At)
            {
                Assert.Fail(
                    $"{reports[i - 1].Replica} {reports[i - 1].Kind} ({reports[i - 1].At:HH:mm:ss.fff}) came after " +
                    $"{reports[i].Replica} {reports[i].Kind} ({reports[i].At:HH:mm:ss.fff})");
            }
        }
    }

    /// <summary>Asserts that <paramref name="later"/> came after <paramref name="start"/>, within <paramref name="bound"/>.</summary>
    public static TimeSpan Within(DateTimeOffset start, ReplicaEvent later, TimeSpan bound)
    {
        var elapsed = later.At - start;
        Assert.InRange(elapsed, TimeSpan.Zero, bound);
        return elapsed;
    }

    public static bool IsLeading(ReplicaEventKind kind) =>
        kind is ReplicaEventKind.LeadsTheFirstActivation or ReplicaEventKind.LeadsTheTakeover or ReplicaEventKind.LeadsAgain;
}
