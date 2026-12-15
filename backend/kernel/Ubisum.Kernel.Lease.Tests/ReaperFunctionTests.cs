using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The reaper's function on PostgreSQL 18 (Kernel spec 4.11, "The reaper"; 5.7; the author, 29.11: "The pgSQL should
/// have its own tests"; spike 57's): sessions opened here, each with its process's Application Name, stand for
/// processes; the threshold is a parameter, so a test waits 1.5 s, not 10. Each test has its own capability, so the
/// reaper sees only its sessions.
/// </summary>
public sealed class ReaperFunctionTests(PostgreSqlServer server)
{
    private static readonly TimeSpan TestSilence = TimeSpan.FromSeconds(1);
    private static readonly TimeSpan LongerThanTheSilence = TimeSpan.FromMilliseconds(1500);
    private const string Caller = "cap:0000000f:caller";

    [Fact]
    public async Task Every_session_of_a_silent_holder_is_ended_and_the_try_after_it_finds_the_lock_free()
    {
        var capability = await server.CreateCapabilityAsync();
        const string ghost = "cap:00000001:ghost";
        await using var holder = await capability.OpenAsProcessAsync(ghost);
        await TakeSharedAsync(holder);
        await using var sibling = await capability.OpenAsProcessAsync(ghost);
        await using var caller = await capability.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();

        var reaped = await TerminateSilentHoldersAsync(caller, TestSilence);

        Assert.Equal(
            new[] { (ghost, holder.ProcessID, "terminated"), (ghost, sibling.ProcessID, "terminated") }.OrderBy(session => session.ProcessID),
            reaped.OrderBy(session => session.Pid));
        Assert.True(await ScalarAsync<bool>(caller, $"SELECT pg_try_advisory_lock({AdvisoryLockKeys.Lease})"), "the exclusive try right after the reaper");
        Assert.Equal(0L, await ScalarAsync<long>(caller, $"SELECT count(*) FROM pg_stat_activity WHERE application_name = '{ghost}'"));
    }

    [Fact]
    public async Task A_holder_with_a_fresh_sign_of_life_is_not_ended()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var holder = await capability.OpenAsProcessAsync("cap:00000002:alive");
        await TakeSharedAsync(holder);
        await using var caller = await capability.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();
        await ScalarAsync<int>(holder, "SELECT 1");

        Assert.Empty(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal(1, await ScalarAsync<int>(holder, "SELECT 1"));
    }

    [Fact]
    public async Task One_session_alive_is_a_sign_of_life_for_all_the_sessions_of_its_process()
    {
        var capability = await server.CreateCapabilityAsync();
        const string process = "cap:00000003:busy-pool";
        await using var holder = await capability.OpenAsProcessAsync(process);
        await TakeSharedAsync(holder);
        await using var pool = await capability.OpenAsProcessAsync(process);
        await using var caller = await capability.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();
        await ScalarAsync<int>(pool, "SELECT 1");

        Assert.Empty(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal(1, await ScalarAsync<int>(holder, "SELECT 1"));
    }

    [Fact]
    public async Task Its_own_process_is_never_ended_however_silent()
    {
        var capability = await server.CreateCapabilityAsync();
        const string me = "cap:00000004:me";
        await using var mine = await capability.OpenAsProcessAsync(me);
        await TakeSharedAsync(mine);
        await using var caller = await capability.OpenAsProcessAsync(me);
        await WaitLongerThanTheSilenceAsync();

        Assert.Empty(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal(1, await ScalarAsync<int>(mine, "SELECT 1"));
    }

    [Fact]
    public async Task A_silent_process_holding_another_key_is_not_ended()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var other = await capability.OpenAsProcessAsync("cap:00000005:other-key");
        await ExecuteAsync(other, $"SELECT pg_advisory_lock({AdvisoryLockKeys.Migration})");
        await ExecuteAsync(other, $"SELECT pg_advisory_lock({unchecked((int)AdvisoryLockKeys.Lease)})");   // an int key: the low word alone
        await ExecuteAsync(other, "SELECT pg_advisory_lock(1430407507, 1279607123)");                            // the two words as an (int, int) key
        await using var idle = await capability.OpenAsProcessAsync("cap:00000006:idle");
        await using var caller = await capability.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();

        Assert.Empty(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal(1, await ScalarAsync<int>(other, "SELECT 1"));
        Assert.Equal(1, await ScalarAsync<int>(idle, "SELECT 1"));
    }

    [Fact]
    public async Task A_silent_session_holding_the_key_in_both_modes_is_ended_once_and_listed_once()
    {
        var capability = await server.CreateCapabilityAsync();
        const string ghost = "cap:00000007:both-modes";
        await using var holder = await capability.OpenAsProcessAsync(ghost);
        await TakeSharedAsync(holder);
        Assert.True(await ScalarAsync<bool>(holder, $"SELECT pg_try_advisory_lock({AdvisoryLockKeys.Lease})"), "its own shared lock does not conflict");
        await using var caller = await capability.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();

        var only = Assert.Single(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal((ghost, holder.ProcessID, "terminated"), only);
    }

    [Fact]
    public async Task Another_capabilitys_holder_is_neither_seen_nor_ended()
    {
        var mine = await server.CreateCapabilityAsync();
        var theirs = await server.CreateCapabilityAsync();
        await using var holder = await theirs.OpenAsProcessAsync("cap:00000008:theirs");
        await TakeSharedAsync(holder);
        await using var caller = await mine.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();

        Assert.Empty(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal(1, await ScalarAsync<int>(holder, "SELECT 1"));
    }

    [Fact]
    public async Task A_silent_holders_session_of_another_role_with_its_name_breaks_nothing()
    {
        var capability = await server.CreateCapabilityAsync();
        const string ghost = "cap:00000009:ghost-with-ddl";
        await using var holder = await capability.OpenAsProcessAsync(ghost);
        await TakeSharedAsync(holder);
        await using var ddl = await capability.OpenAsDdlAsync(ghost);
        await using var caller = await capability.OpenAsProcessAsync(Caller);
        await WaitLongerThanTheSilenceAsync();

        var only = Assert.Single(await TerminateSilentHoldersAsync(caller, TestSilence));
        Assert.Equal((ghost, holder.ProcessID, "terminated"), only);
    }

    [Fact]
    public async Task Only_the_capabilitys_runtime_role_may_call_it()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();
        Assert.Empty(await TerminateSilentHoldersAsync(runtime, Reaper.Silence));

        await using var stranger = await capability.OpenAsStrangerAsync();
        var refused = await Assert.ThrowsAsync<PostgresException>(() => TerminateSilentHoldersAsync(stranger, Reaper.Silence));
        Assert.Equal(PostgresErrorCodes.InsufficientPrivilege, refused.SqlState);
    }

    [Fact]
    public async Task The_DDL_role_owns_it_and_it_is_security_invoker()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var admin = await capability.OpenAsAdminAsync();

        Assert.Equal(
            [$"{capability.DdlRole} false"],
            await Sql.ColumnAsync(admin, $"SELECT pg_get_userbyid(proowner) || ' ' || prosecdef FROM pg_proc WHERE oid = to_regprocedure('{Reaper.Signature}')"));
    }

    [Fact]
    public async Task Run_again_it_changes_nothing()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var admin = await capability.OpenAsAdminAsync();
        var before = await Sql.ColumnAsync(admin, $"SELECT oid::text || ' ' || coalesce(proacl::text, '') FROM pg_proc WHERE oid = to_regprocedure('{Reaper.Signature}')");

        await capability.EnsureSchemaAsync();

        Assert.Equal(before, await Sql.ColumnAsync(admin, $"SELECT oid::text || ' ' || coalesce(proacl::text, '') FROM pg_proc WHERE oid = to_regprocedure('{Reaper.Signature}')"));
    }

    [Fact]
    public async Task The_roles_step_refuses_the_frozen_function_with_its_body_changed_even_by_one_space()
    {
        var capability = await server.CreateCapabilityAsync();
        await using (var admin = await capability.OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"SET ROLE {capability.DdlRole}");
            await Sql.ExecuteAsync(
                admin,
                Reaper.Text
                    .Replace("CREATE FUNCTION", "CREATE OR REPLACE FUNCTION", StringComparison.Ordinal)
                    .Replace("\nBEGIN\n", "\nBEGIN \n", StringComparison.Ordinal));
        }

        var refused = await Assert.ThrowsAsync<FrozenFunctionChangedException>(capability.EnsureSchemaAsync);
        Assert.Contains("its body differs", refused.Message, StringComparison.Ordinal);
    }

    private static Task WaitLongerThanTheSilenceAsync() => Task.Delay(LongerThanTheSilence, TestContext.Current.CancellationToken);

    private static Task TakeSharedAsync(NpgsqlConnection connection) =>
        ExecuteAsync(connection, $"SELECT pg_advisory_lock_shared({AdvisoryLockKeys.Lease})");

    private static async Task<List<(string ApplicationName, int Pid, string Outcome)>> TerminateSilentHoldersAsync(
        NpgsqlConnection caller, TimeSpan silence)
    {
        await using var command = new NpgsqlCommand($"SELECT application_name, pid, outcome FROM {Reaper.Function}(@silence, @me)", caller);
        command.Parameters.AddWithValue("silence", silence);
        command.Parameters.AddWithValue("me", new NpgsqlConnectionStringBuilder(caller.ConnectionString).ApplicationName ?? "");
        await using var reader = await command.ExecuteReaderAsync(TestContext.Current.CancellationToken);
        var reaped = new List<(string, int, string)>();
        while (await reader.ReadAsync(TestContext.Current.CancellationToken))
        {
            reaped.Add((reader.GetString(0), reader.GetInt32(1), reader.GetString(2)));
        }

        return reaped;
    }

    private static Task ExecuteAsync(NpgsqlConnection connection, string sql) => Sql.ExecuteAsync(connection, sql);

    private static async Task<T> ScalarAsync<T>(NpgsqlConnection connection, string sql)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        return (T)(await command.ExecuteScalarAsync(TestContext.Current.CancellationToken))!;
    }
}
