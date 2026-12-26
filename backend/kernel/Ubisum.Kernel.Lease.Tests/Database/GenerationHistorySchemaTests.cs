using Npgsql;
using Ubisum.Kernel.Testing;
using static Ubisum.Kernel.Testing.Sql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The generation history's table, made by the Kernel's part of the roles step (Kernel spec 4.11, "The generation",
/// item 3; 5.7), on PostgreSQL 18.
/// </summary>
public sealed class GenerationHistorySchemaTests(PostgreSqlServer server)
{
    private const string _older = "20261214T0900000000000Z";
    private const string _newer = "20261214T1000000000000Z";

    [Fact]
    public async Task The_DDL_role_owns_the_schema_and_the_table()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var admin = await capability.OpenAsAdminAsync();

        Assert.Equal(
            [capability.DdlRole.Name, capability.DdlRole.Name],
            await ColumnAsync(admin, """
                SELECT pg_get_userbyid(nspowner)::text FROM pg_namespace WHERE nspname = 'kernel'
                UNION ALL SELECT tableowner::text FROM pg_tables WHERE schemaname = 'kernel' AND tablename = 'kernel_generations'
                """));
    }

    [Fact]
    public async Task The_runtime_role_reads_inserts_and_updates()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();

        await InsertAsync(runtime, _older, "Registered");
        await ExecuteAsync(runtime, $"UPDATE kernel.kernel_generations SET ready_at = now() WHERE stamp = '{_older}'");

        Assert.Equal(["Registered"], await ColumnAsync(runtime, "SELECT state FROM kernel.kernel_generations"));
    }

    [Theory]
    [InlineData("DELETE FROM kernel.kernel_generations")]
    [InlineData("TRUNCATE kernel.kernel_generations")]
    [InlineData("ALTER TABLE kernel.kernel_generations ADD COLUMN intruder int")]
    [InlineData("DROP TABLE kernel.kernel_generations")]
    [InlineData("CREATE TABLE kernel.intruder (x int)")]
    [InlineData("CREATE TABLE public.intruder (x int)")]
    public async Task The_runtime_role_never_deletes_nor_changes_the_schema(string sql)
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();

        await RefusedAsync(runtime, sql, PostgresErrorCodes.InsufficientPrivilege);
    }

    [Fact]
    public async Task Run_again_it_changes_nothing()
    {
        var capability = await server.CreateCapabilityAsync();
        await using (var runtime = await capability.OpenAsRuntimeAsync())
        {
            await InsertAsync(runtime, _older, "Active");
        }

        await capability.EnsureSchemaAsync();

        await using var again = await capability.OpenAsRuntimeAsync();
        Assert.Equal([$"{_older} Active"], await ColumnAsync(again, "SELECT stamp || ' ' || state FROM kernel.kernel_generations"));
    }

    [Theory]
    [InlineData("2026-12-14T09:00:00Z")]       // not the stamp's format
    [InlineData("20261214T090000Z")]           // without the fractions of a second (4.11 item 1)
    [InlineData("20261214T0900000000000")]     // no Z
    public async Task A_stamp_not_in_its_format_is_refused(string stamp)
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();

        await RefusedAsync(runtime, Insert(stamp, "Registered"), PostgresErrorCodes.CheckViolation);
    }

    [Fact]
    public async Task A_state_not_of_the_four_is_refused()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();

        await RefusedAsync(runtime, Insert(_older, "Stopped"), PostgresErrorCodes.CheckViolation);
    }

    /// <summary>
    /// The handover's write (4.11, the candidate loop): the older generation Superseded and the newer Activating in one
    /// UPDATE. A plain unique index, checked row by row, passes or fails by the rows' physical order; the deferred
    /// constraint, checked at the commit, passes in both.
    /// </summary>
    [Theory]
    [InlineData(_older, _newer)]
    [InlineData(_newer, _older)]
    public async Task One_UPDATE_switches_the_current_generation_whatever_the_rows_order(string first, string second)
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();
        await InsertAsync(runtime, first, first == _older ? "Active" : "Registered");
        await InsertAsync(runtime, second, second == _older ? "Active" : "Registered");

        await ExecuteAsync(runtime, $"""
            UPDATE kernel.kernel_generations
            SET state = CASE WHEN stamp = '{_newer}' THEN 'Activating' ELSE 'Superseded' END
            WHERE stamp IN ('{_older}', '{_newer}')
            """);

        Assert.Equal(
            [$"{_older} Superseded", $"{_newer} Activating"],
            await ColumnAsync(runtime, "SELECT stamp || ' ' || state FROM kernel.kernel_generations ORDER BY stamp"));
    }

    [Fact]
    public async Task Two_current_generations_fail_at_the_commit()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();
        await InsertAsync(runtime, _older, "Active");

        await using var transaction = await runtime.BeginTransactionAsync(TestContext.Current.CancellationToken);
        await ExecuteAsync(runtime, Insert(_newer, "Activating"));   // deferred: the statement passes
        var refused = await Assert.ThrowsAsync<PostgresException>(
            () => transaction.CommitAsync(TestContext.Current.CancellationToken));

        Assert.Equal(PostgresErrorCodes.ExclusionViolation, refused.SqlState);
        Assert.Equal("kernel_generations_one_current", refused.ConstraintName);
    }

    [Fact]
    public async Task A_second_current_generation_outside_a_transaction_fails_at_once()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();
        await InsertAsync(runtime, _older, "Active");

        await RefusedAsync(runtime, Insert(_newer, "Activating"), PostgresErrorCodes.ExclusionViolation);
    }

    [Fact]
    public async Task Superseded_and_Registered_rows_are_many()
    {
        var capability = await server.CreateCapabilityAsync();
        await using var runtime = await capability.OpenAsRuntimeAsync();

        await InsertAsync(runtime, "20261214T0700000000000Z", "Superseded");
        await InsertAsync(runtime, "20261214T0800000000000Z", "Superseded");
        await InsertAsync(runtime, _older, "Registered");
        await InsertAsync(runtime, _newer, "Registered");

        Assert.Equal(["4"], await ColumnAsync(runtime, "SELECT count(*)::text FROM kernel.kernel_generations"));
    }

    private static string Insert(string stamp, string state) =>
        $"""
        INSERT INTO kernel.kernel_generations (stamp, revision, app_version, state)
        VALUES ('{stamp}', 'core--g{stamp[..8]}', '1.0.0', '{state}')
        """;

    private static Task InsertAsync(NpgsqlConnection connection, string stamp, string state) =>
        ExecuteAsync(connection, Insert(stamp, state));
}
