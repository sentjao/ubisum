using Npgsql;
using static Ubisum.Spike.Lease.ReplicaEventKind;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// Opening the lease's connection at start - retried, never fatal (Kernel spec 4.11, the lease, item 6; 5.9: "too many
/// clients" in a deployment's overlap). The server's refusal is real: a login role with <c>CONNECTION LIMIT 1</c>,
/// its one connection taken by an occupier - PostgreSQL answers 53300, as when max_connections is reached.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class StartScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    private const string Limited = "spike_limited";

    [Fact]
    public async Task TooManyClientsAtStartIsRetriedUntilAConnectionIsFreeThenTheReplicaStartsAsUsual()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        await CreateTheLimitedRoleAsync();
        var occupier = await OpenAsLimitedAsync("lease:0000000a:occupier");

        var a1 = scene.Start("A1", Generation.A, connectionString: LimitedConnectionString());
        var refused = await a1.ReportsAsync(LeaseConnectionRefused);
        Assert.Contains("53300: too many connections for role \"spike_limited\"", refused.Text, StringComparison.Ordinal);

        // Several attempts, one report, no exit.
        await scene.Timeline.AssertNothingDuringAsync(
            report => report.Replica == "A1" && report.Kind is SessionOpened or Stopped or Killed || report.Text.StartsWith("CRASHED", StringComparison.Ordinal),
            TimeSpan.FromSeconds(3),
            "A1 opened, ended or crashed while its role's one connection was taken");
        Assert.Single(scene.Timeline.Reports, report => report.Kind == LeaseConnectionRefused);

        await occupier.DisposeAsync();
        var freed = DateTimeOffset.Now;
        Bounds.Within(freed, await a1.ReportsAsync(SessionOpened), LeaseOpening.Pause + TimeSpan.FromSeconds(1));
        await a1.ReportsAsync(GateOpened);
        Assert.Equal("Active", (await database.RowOfAsync(Generation.A)).State);
    }

    [Fact]
    public async Task AStopWhileTheAttemptsGoOnEndsTheRunCleanly()
    {
        await using var scene = await Scene.BeginAsync(database, output);
        await CreateTheLimitedRoleAsync();
        await using var occupier = await OpenAsLimitedAsync("lease:0000000b:occupier");

        var a1 = scene.Start("A1", Generation.A, connectionString: LimitedConnectionString());
        await a1.ReportsAsync(LeaseConnectionRefused);

        Assert.Equal(ReplicaExit.Stopped, await a1.StopAsync());
        Assert.Empty(await database.HistoryAsync());
    }

    // The replica's runtime role in miniature: what it reads and writes, and the reaper's function (5.7).
    private Task CreateTheLimitedRoleAsync() =>
        database.ExecuteAsync(
            $"""
            DO $$
            BEGIN
                IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname = '{Limited}') THEN
                    CREATE ROLE {Limited} LOGIN PASSWORD 'spike' CONNECTION LIMIT 1;
                END IF;
            END
            $$;
            GRANT CONNECT ON DATABASE {SpikeDatabase.Capability.Database} TO {Limited};
            GRANT USAGE ON SCHEMA kernel TO {Limited};
            GRANT SELECT, INSERT, UPDATE ON kernel.kernel_generations TO {Limited};
            GRANT EXECUTE ON FUNCTION {Reaper.Function}(interval, text) TO {Limited};
            """);

    private string LimitedConnectionString() =>
        new NpgsqlConnectionStringBuilder(database.ConnectionString) { Username = Limited, Password = "spike" }.ConnectionString;

    private async Task<NpgsqlConnection> OpenAsLimitedAsync(string applicationName)
    {
        var connection = new NpgsqlConnection(
            new NpgsqlConnectionStringBuilder(LimitedConnectionString()) { ApplicationName = applicationName, Pooling = false }.ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        return connection;
    }
}
