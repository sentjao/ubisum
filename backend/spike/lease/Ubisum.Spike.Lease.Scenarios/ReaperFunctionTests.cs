using Npgsql;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// The reaper's function on its own, on a real PostgreSQL 18 (Kernel spec 4.11, "The reaper"; 5.7; the author,
/// 29.11: "The pgSQL should have its own tests"): sessions opened here, each with its own Application Name, stand
/// for processes; the threshold is a parameter, so a test waits 1.5 s, not 10.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class ReaperFunctionTests(SpikeDatabase database)
{
    private static readonly TimeSpan TestSilence = TimeSpan.FromSeconds(1);
    private static readonly TimeSpan LongerThanTheSilence = TimeSpan.FromMilliseconds(1500);

    [Fact]
    public async Task EverySessionOfASilentHolderIsEndedAndTheTryInTheSameRoundFindsTheLockFree()
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        const string ghost = "lease:00000001:ghost";
        await using var holder = await database.OpenAsync(ghost);
        await TakeSharedAsync(holder);
        await using var sibling = await database.OpenAsync(ghost);
        await using var caller = await database.OpenAsync("lease:0000000f:caller");
        await Task.Delay(LongerThanTheSilence, CancellationToken.None);

        var reaped = await Session(caller).TerminateSilentHoldersAsync(TestSilence, CancellationToken.None);

        var expected = new[] { (ghost, holder.ProcessID, "terminated"), (ghost, sibling.ProcessID, "terminated") }
            .OrderBy(session => session.ProcessID).ToArray();
        Assert.Equal(expected, reaped.Select(session => (session.ApplicationName, session.Pid, session.Outcome)).OrderBy(session => session.Pid).ToArray());
        Assert.True(await ScalarAsync<bool>(caller, "SELECT pg_try_advisory_lock(42)"), "the exclusive try right after the reaper");
        Assert.True(await ScalarAsync<bool>(caller, "SELECT pg_advisory_unlock(42)"));
        Assert.Equal(0L, await ScalarAsync<long>(caller, $"SELECT count(*) FROM pg_stat_activity WHERE application_name = '{ghost}'"));
    }

    [Fact]
    public async Task AHolderWithAFreshSignOfLifeIsNotEnded()
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        await using var holder = await database.OpenAsync("lease:00000002:alive");
        await TakeSharedAsync(holder);
        await using var caller = await database.OpenAsync("lease:0000000f:caller");
        await Task.Delay(LongerThanTheSilence, CancellationToken.None);
        await ScalarAsync<int>(holder, "SELECT 1");

        Assert.Empty(await Session(caller).TerminateSilentHoldersAsync(TestSilence, CancellationToken.None));
        Assert.Equal(1, await ScalarAsync<int>(holder, "SELECT 1"));
    }

    [Fact]
    public async Task OneSessionAliveIsASignOfLifeForAllTheSessionsOfItsProcess()
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        const string process = "lease:00000003:busy-pool";
        await using var holder = await database.OpenAsync(process);
        await TakeSharedAsync(holder);
        await using var pool = await database.OpenAsync(process);
        await using var caller = await database.OpenAsync("lease:0000000f:caller");
        await Task.Delay(LongerThanTheSilence, CancellationToken.None);
        await ScalarAsync<int>(pool, "SELECT 1");

        Assert.Empty(await Session(caller).TerminateSilentHoldersAsync(TestSilence, CancellationToken.None));
        Assert.Equal(1, await ScalarAsync<int>(holder, "SELECT 1"));
    }

    [Fact]
    public async Task ItsOwnProcessIsNeverEndedHoweverSilent()
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        const string me = "lease:00000004:me";
        await using var mine = await database.OpenAsync(me);
        await TakeSharedAsync(mine);
        await using var caller = await database.OpenAsync(me);
        await Task.Delay(LongerThanTheSilence, CancellationToken.None);

        Assert.Empty(await Session(caller).TerminateSilentHoldersAsync(TestSilence, CancellationToken.None));
        Assert.Equal(1, await ScalarAsync<int>(mine, "SELECT 1"));
    }

    [Fact]
    public async Task ASilentProcessHoldingNothingOnTheKeyIsNotEnded()
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        await using var idle = await database.OpenAsync("lease:00000005:idle");
        await using var caller = await database.OpenAsync("lease:0000000f:caller");
        await Task.Delay(LongerThanTheSilence, CancellationToken.None);

        Assert.Empty(await Session(caller).TerminateSilentHoldersAsync(TestSilence, CancellationToken.None));
        Assert.Equal(1, await ScalarAsync<int>(idle, "SELECT 1"));
    }

    [Fact]
    public async Task ASilentSessionHoldingTheKeyInBothModesIsEndedOnceAndListedOnce()
    {
        await database.WaitUntilNobodyHoldsTheLeaseAsync();
        const string ghost = "lease:00000006:both-modes";
        await using var holder = await database.OpenAsync(ghost);
        await TakeSharedAsync(holder);
        Assert.True(await ScalarAsync<bool>(holder, "SELECT pg_try_advisory_lock(42)"), "its own shared lock does not conflict");
        Assert.Equal(2L, await ScalarAsync<long>(
            holder, "SELECT count(*) FROM pg_locks WHERE locktype = 'advisory' AND objid = 42 AND pid = pg_backend_pid()"));
        await using var caller = await database.OpenAsync("lease:0000000f:caller");
        await Task.Delay(LongerThanTheSilence, CancellationToken.None);

        var reaped = await Session(caller).TerminateSilentHoldersAsync(TestSilence, CancellationToken.None);

        var only = Assert.Single(reaped);
        Assert.Equal((ghost, holder.ProcessID, "terminated"), (only.ApplicationName, only.Pid, only.Outcome));
    }

    [Fact]
    public async Task OnlyTheGrantedRuntimeRoleMayCallIt()
    {
        await database.ExecuteAsync(
            """
            DO $$
            BEGIN
                IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'spike_runtime') THEN
                    CREATE ROLE spike_runtime LOGIN PASSWORD 'spike';
                END IF;
                IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'spike_other') THEN
                    CREATE ROLE spike_other LOGIN PASSWORD 'spike';
                END IF;
            END
            $$;
            GRANT USAGE ON SCHEMA kernel TO spike_runtime, spike_other;
            GRANT EXECUTE ON FUNCTION kernel.terminate_silent_lease_holders(interval, text) TO spike_runtime;
            """);

        await using var runtime = await OpenAsAsync("spike_runtime");
        Assert.Empty(await Session(runtime).TerminateSilentHoldersAsync(Reaper.Silence, CancellationToken.None));

        // EXECUTE is revoked from PUBLIC by the roles step (5.7): another capability's runtime role is refused.
        await using var other = await OpenAsAsync("spike_other");
        var refused = await Assert.ThrowsAsync<PostgresException>(
            () => Session(other).TerminateSilentHoldersAsync(Reaper.Silence, CancellationToken.None));
        Assert.Equal(PostgresErrorCodes.InsufficientPrivilege, refused.SqlState);
    }

    [Fact]
    public async Task ItIsSecurityInvokerAndTheRolesStepRunAgainChangesNothing()
    {
        await using var admin = await database.OpenAsync();
        Assert.False(await ScalarAsync<bool>(
            admin, $"SELECT prosecdef FROM pg_proc WHERE oid = to_regprocedure('{Reaper.Function}(interval, text)')"));
        await new RolesStep(admin).RunAsync(runtimeRole: null, CancellationToken.None);
    }

    [Fact]
    public async Task TheRolesStepRefusesTheFrozenFunctionWithItsBodyChangedEvenByOneSpace()
    {
        await using var admin = await database.OpenAsync();
        var changed = Reaper.Text
            .Replace("CREATE FUNCTION", "CREATE OR REPLACE FUNCTION", StringComparison.Ordinal)
            .Replace("\nBEGIN\n", "\nBEGIN \n", StringComparison.Ordinal);
        await ExecuteAsync(admin, changed);
        try
        {
            var refused = await Assert.ThrowsAsync<FrozenFunctionChangedException>(
                () => new RolesStep(admin).RunAsync(runtimeRole: null, CancellationToken.None));
            Assert.Contains("its body differs", refused.Message, StringComparison.Ordinal);
        }
        finally
        {
            // Restored for the other tests: dropped, then created again by the roles step.
            await ExecuteAsync(admin, $"DROP FUNCTION {Reaper.Function}(interval, text)");
            await new RolesStep(admin).RunAsync(runtimeRole: null, CancellationToken.None);
        }
    }

    // A caller's lease session: its identity - the reaper's `me` - is its connection's own Application Name.
    private static LeaseSession Session(NpgsqlConnection connection)
    {
        var me = ProcessIdentity.Of(new NpgsqlConnectionStringBuilder(connection.ConnectionString).ApplicationName ?? "");
        return new LeaseSession(connection, me, new Journal(me.Value, _ => { }, TimeProvider.System));
    }

    private async Task<NpgsqlConnection> OpenAsAsync(string role)
    {
        var builder = new NpgsqlConnectionStringBuilder(database.ConnectionString)
        {
            Username = role, Password = "spike", ApplicationName = $"lease:0000000e:{role}", Pooling = false,
        };
        var connection = new NpgsqlConnection(builder.ConnectionString);
        await connection.OpenAsync(CancellationToken.None);
        return connection;
    }

    private static Task TakeSharedAsync(NpgsqlConnection connection) =>
        ExecuteAsync(connection, "SELECT pg_advisory_lock_shared(42)");

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(CancellationToken.None);
    }

    private static async Task<T> ScalarAsync<T>(NpgsqlConnection connection, string sql)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        return (T)(await command.ExecuteScalarAsync(CancellationToken.None))!;
    }
}
