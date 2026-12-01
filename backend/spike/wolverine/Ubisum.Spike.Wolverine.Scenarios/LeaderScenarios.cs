using System.Diagnostics;
using Microsoft.Extensions.Hosting;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Wolverine's leader when its process dies or freezes (01.12; the author: "יאללה"). Wolverine 6.66.0 elects the leader
/// of a main store by a session-level advisory lock on a connection of its own, named by Wolverine itself
/// (<c>wolverine-advisory-lock:WolverineEnvelopeStorage</c>), its id the schema name's hash; the leader assigns every
/// agent - each database's durability agent among them - and ejects stale nodes. PostgreSQL releases a session's lock
/// only when the session ends: at once when the process is killed (its sockets closed), never while a frozen process's
/// kernel still keeps the socket - so a host that vanished without closing it holds the lock until the server's keepalive.
/// A is the leader (a process of its own, so that it can be killed or frozen), B a second node of the same store.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class LeaderScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private static readonly TimeSpan Leadership = TimeSpan.FromSeconds(60);
    private static readonly TimeSpan Frozen = TimeSpan.FromSeconds(45);

    [Fact]
    public async Task AKilledLeadersLockPassesToTheOtherNode()
    {
        var schema = database.NewSchema();
        using var a = ReplicaProcess.Start(database.ConnectionString, schema, "A");
        var leaderA = await LeaderAsync(except: null);
        using var b = SpikeHost.Build(database.ConnectionString, schema, "B");
        await b.StartAsync(CancellationToken.None);
        await Task.Delay(TimeSpan.FromSeconds(5), CancellationToken.None);
        Assert.Equal([leaderA], await database.LeaderLockHoldersAsync());

        var killed = a.Kill();
        var leaderB = await LeaderAsync(except: leaderA);
        output.WriteLine($"A killed - the leader's lock held by another session (B's) {(DateTimeOffset.UtcNow - killed).TotalMilliseconds:0} ms later");
        Assert.NotEqual(leaderA, leaderB);
        await b.StopAsync(CancellationToken.None);
    }

    [Fact]
    public async Task AFrozenLeaderKeepsItsLockUntilItsProcessDies()
    {
        var schema = database.NewSchema();
        using var a = ReplicaProcess.Start(database.ConnectionString, schema, "A");
        var leaderA = await LeaderAsync(except: null);
        using var b = SpikeHost.Build(database.ConnectionString, schema, "B");
        await b.StartAsync(CancellationToken.None);
        await Task.Delay(TimeSpan.FromSeconds(5), CancellationToken.None);

        a.Freeze();
        await Task.Delay(Frozen, CancellationToken.None);
        var holders = await database.LeaderLockHoldersAsync();
        output.WriteLine($"A frozen {Frozen.TotalSeconds:0} s - the leader's lock held by [{string.Join(", ", holders)}] (A's session {leaderA})");
        Assert.Equal([leaderA], holders);

        var killed = a.Kill();
        var leaderB = await LeaderAsync(except: leaderA);
        output.WriteLine($"then A killed - the lock held by another session (B's) {(DateTimeOffset.UtcNow - killed).TotalMilliseconds:0} ms later");
        Assert.NotEqual(leaderA, leaderB);
        await b.StopAsync(CancellationToken.None);
    }

    /// <summary>The one session holding the leader's lock, other than <paramref name="except"/>, waited for.</summary>
    private async Task<int> LeaderAsync(int? except)
    {
        var waited = Stopwatch.StartNew();
        while (waited.Elapsed < Leadership)
        {
            var holders = await database.LeaderLockHoldersAsync();
            if (holders is [var holder] && holder != except)
            {
                return holder;
            }

            await Task.Delay(TimeSpan.FromMilliseconds(100), CancellationToken.None);
        }

        throw new TimeoutException($"no leader's lock other than {except} within {Leadership.TotalSeconds:0} s");
    }
}
