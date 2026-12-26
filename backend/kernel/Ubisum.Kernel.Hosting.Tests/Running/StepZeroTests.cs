using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Testing;
using Weasel.Core;
using Weasel.Postgresql.Tables;
using static Ubisum.Kernel.Hosting.Tests.MigrationModel;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// Post-lease step 0 in a real Generic Host on PostgreSQL 18 (Kernel spec 4.11, the handover, step 5; 11.1; plan row
/// 1.12c, point 4; the author, 20.12): what the start left for it — a unique index, a foreign key, a check, a changed
/// function — applied once the lease is had; run again, nothing; an object the start created and lost again before the
/// admission created again; a transient failure retried; two capabilities in one host, each with its own gate (row 1.13).
/// A "release" is the model a host
/// starts with; an earlier one is started and stopped first. The failed step's exit is in <see cref="StepZeroExitTests"/>.
/// </summary>
public sealed class StepZeroTests(PostgreSqlServer server)
{
    private const int _leftForStepZero = 4323;
    private const int _stepZeroApplied = 4330;
    private const int _stepZeroNoChanges = 4331;
    private const int _stepZeroRetried = 4332;

    [Fact]
    public async Task A_unique_index_left_by_the_start_is_created_by_step_zero()
    {
        var database = await server.CreateCapabilityAsync("step-zero-unique-index");
        await StartAndStopAsync<StepZeroUniqueIndex>(Release<IStepZeroUniqueIndexStore>(Widgets()));
        await using var host = TestHost.Of<StepZeroUniqueIndex>(server, Stamps.Own, before: Release<IStepZeroUniqueIndexStore>(Widgets(WithUniqueName)));

        await host.StartAsync();
        var stepZero = await StepZeroAsync(host);

        Assert.Contains(host.Log.Lines, line => line.EventId == _leftForStepZero && line.Text.Contains("ux_widgets_name", StringComparison.Ordinal));
        Assert.Equal("step-zero-unique-index: step 0: 1 changes", stepZero.Text);
        Assert.Equal(["ux_widgets_name"], await database.ColumnAsync("SELECT indexname FROM pg_catalog.pg_indexes WHERE indexname = 'ux_widgets_name'"));
    }

    [Fact]
    public async Task A_foreign_key_left_by_the_start_is_created_by_step_zero()
    {
        var database = await server.CreateCapabilityAsync("step-zero-foreign-key");
        await StartAndStopAsync<StepZeroForeignKey>(Release<IStepZeroForeignKeyStore>(Owners(), Widgets(WithOwner)));
        await using var host = TestHost.Of<StepZeroForeignKey>(
            server,
            Stamps.Own,
            before: Release<IStepZeroForeignKeyStore>(Owners(), Widgets(WithOwnersKey)));

        await host.StartAsync();
        var stepZero = await StepZeroAsync(host);

        Assert.Contains(host.Log.Lines, line => line.EventId == _leftForStepZero && line.Text.Contains("fk_widgets_owner", StringComparison.Ordinal));
        Assert.Equal("step-zero-foreign-key: step 0: 1 changes", stepZero.Text);
        Assert.Equal(["fk_widgets_owner"], await ConstraintAsync(database, "fk_widgets_owner"));
    }

    [Fact]
    public async Task A_check_left_by_the_start_is_created_by_step_zero()
    {
        var database = await server.CreateCapabilityAsync("step-zero-check");
        await StartAndStopAsync<StepZeroCheck>(Release<IStepZeroCheckStore>(Widgets()));
        await using var host = TestHost.Of<StepZeroCheck>(server, Stamps.Own, before: Release<IStepZeroCheckStore>(Widgets(WithNameCheck)));

        await host.StartAsync();
        var stepZero = await StepZeroAsync(host);

        Assert.Contains(host.Log.Lines, line => line.EventId == _leftForStepZero && line.Text.Contains("ck_widgets_name", StringComparison.Ordinal));
        Assert.Equal("step-zero-check: step 0: 1 changes", stepZero.Text);
        Assert.Equal(["ck_widgets_name"], await ConstraintAsync(database, "ck_widgets_name"));
    }

    [Fact]
    public async Task A_changed_function_is_replaced_by_step_zero_and_the_runtime_role_calls_its_new_body()
    {
        var database = await server.CreateCapabilityAsync("step-zero-function");
        await StartAndStopAsync<StepZeroFunction>(Release<IStepZeroFunctionStore>(WidgetCount(1)));
        await using var host = TestHost.Of<StepZeroFunction>(server, Stamps.Own, before: Release<IStepZeroFunctionStore>(WidgetCount(2)));

        await host.StartAsync();
        var stepZero = await StepZeroAsync(host);

        Assert.Equal("step-zero-function: step 0: 1 changes", stepZero.Text);
        await using var runtime = await database.OpenAsRuntimeRoleAsync();
        Assert.Equal(["2"], await Sql.ColumnAsync(runtime, $"SELECT {Schema}.widget_count()::text"));
    }

    [Fact]
    public async Task Step_zero_run_again_by_the_next_leader_has_no_changes()
    {
        var database = await server.CreateCapabilityAsync("step-zero-again");
        await StartAndStopAsync<StepZeroAgain>(Release<IStepZeroAgainStore>(Owners(), Widgets(WithOwner), WidgetCount(1)));
        var release = Release<IStepZeroAgainStore>(Owners(), Widgets(WithEveryRestriction), WidgetCount(2));
        await using (var first = TestHost.Of<StepZeroAgain>(server, Stamps.Own, before: release))
        {
            await first.StartAsync();
            Assert.Equal("step-zero-again: step 0: 4 changes", (await StepZeroAsync(first)).Text);
            await first.StopAsync();
        }

        // As if the leader had stopped after step 0, before Active: the next leader runs every step again (4.11).
        await using (var admin = await database.OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"UPDATE kernel.kernel_generations SET state = 'Activating' WHERE stamp = '{Stamps.Own}'");
        }

        await using var again = TestHost.Of<StepZeroAgain>(server, Stamps.Own, before: release);
        await again.StartAsync();
        var stepZero = await StepZeroAsync(again);

        Assert.Equal(_stepZeroNoChanges, stepZero.EventId);
        Assert.DoesNotContain(again.Log.Lines, line => line.EventId == _leftForStepZero);
    }

    [Fact]
    public async Task An_object_the_start_created_and_lost_before_the_admission_is_created_again_by_step_zero()
    {
        var database = await server.CreateCapabilityAsync("step-zero-recreated");
        await StartAndStopAsync<StepZeroRecreated>(Release<IStepZeroRecreatedStore>(Widgets()));
        await using var host = TestHost.Of<StepZeroRecreated>(
            server,
            Stamps.Own,
            before: FirstThenSteps<StepZeroRecreated>.With(
                Release<IStepZeroRecreatedStore>(Widgets(), Owners()),
                () => database.ExecuteAsDdlRoleAsync($"DROP TABLE {Schema}.owners")));

        await host.StartAsync();
        var stepZero = await StepZeroAsync(host);

        Assert.Equal("step-zero-recreated: step 0: 1 changes", stepZero.Text);
        Assert.Equal(
            ["id_step_zero_recreated_ddl"],
            await database.ColumnAsync($"SELECT tableowner FROM pg_catalog.pg_tables WHERE schemaname = '{Schema}' AND tablename = 'owners'"));
    }

    [Fact]
    public async Task A_lock_held_past_the_lock_timeout_is_a_transient_failure_retried_with_a_Warning()
    {
        var database = await server.CreateCapabilityAsync("step-zero-transient");
        await StartAndStopAsync<StepZeroTransient>(Release<IStepZeroTransientStore>(Widgets()));
        await using var holder = await database.OpenAsAdminAsync();
        await using var host = TestHost.Of<StepZeroTransient>(
            server,
            Stamps.Own,
            before: FirstThenSteps<StepZeroTransient>.With(
                Release<IStepZeroTransientStore>(Widgets(WithUniqueName)),
                () => Sql.ExecuteAsync(holder, $"BEGIN; LOCK TABLE {Schema}.widgets IN ACCESS EXCLUSIVE MODE")));

        await host.StartAsync();
        var retried = await host.Log.WaitForAsync(line => line.EventId == _stepZeroRetried);
        await Sql.ExecuteAsync(holder, "ROLLBACK");
        var stepZero = await StepZeroAsync(host);

        Assert.Equal(LogLevel.Warning, retried.Level);
        Assert.StartsWith("step-zero-transient: step 0 failed (55P03: ", retried.Text, StringComparison.Ordinal);
        Assert.Contains("retry 1 of 3 in ", retried.Text, StringComparison.Ordinal);
        Assert.Equal("step-zero-transient: step 0: 1 changes", stepZero.Text);
        Assert.Equal(["ux_widgets_name"], await database.ColumnAsync("SELECT indexname FROM pg_catalog.pg_indexes WHERE indexname = 'ux_widgets_name'"));
    }

    [Fact]
    public async Task Two_capabilities_in_one_host_each_run_their_own_step_zero_in_their_own_database()
    {
        var first = await server.CreateCapabilityAsync("step-zero-first-of-two");
        var second = await server.CreateCapabilityAsync("step-zero-second-of-two");
        await StartAndStopAsync<StepZeroFirstOfTwo>(BothCapabilities(Widgets(), Widgets()), SectionOf(second.Capability));
        var secondMayGoOn = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        await using var host = TestHost.Of<StepZeroFirstOfTwo>(
            server,
            Stamps.Own,
            FirstThenSteps<StepZeroSecondOfTwo>.With(
                BothCapabilities(Widgets(WithUniqueName), Widgets(WithNameCheck)),
                () => secondMayGoOn.Task),
            SectionOf(second.Capability));
        var firstGate = host.GateOf<IStepZeroFirstOfTwoStore>();
        var secondGate = host.GateOf<IStepZeroSecondOfTwoStore>();

        await host.StartAsync();
        await firstGate.WaitAsync(TestContext.Current.CancellationToken).Bounded();
        Assert.True(firstGate.IsOpen);
        Assert.False(secondGate.IsOpen);   // its capability is still in its steps
        secondMayGoOn.SetResult();
        await secondGate.WaitAsync(TestContext.Current.CancellationToken).Bounded();

        Assert.True(secondGate.IsOpen);
        Assert.Contains(host.Log.Lines, line => line.EventId == _stepZeroApplied && line.Text.StartsWith(first.Capability + ":", StringComparison.Ordinal));
        Assert.Contains(host.Log.Lines, line => line.EventId == _stepZeroApplied && line.Text.StartsWith(second.Capability + ":", StringComparison.Ordinal));
        Assert.Equal(["ux_widgets_name"], await first.ColumnAsync("SELECT indexname FROM pg_catalog.pg_indexes WHERE indexname = 'ux_widgets_name'"));
        Assert.Empty(await ConstraintAsync(first, "ck_widgets_name"));
        Assert.Equal(["ck_widgets_name"], await ConstraintAsync(second, "ck_widgets_name"));
        Assert.Empty(await second.ColumnAsync("SELECT indexname FROM pg_catalog.pg_indexes WHERE indexname = 'ux_widgets_name'"));
    }

    // An earlier release: its host started, migrated, and stopped.
    private async Task StartAndStopAsync<TCapability>(
        Action<HostApplicationBuilder> release,
        params (string Key, string? Value)[] settings)
        where TCapability : Capability, new()
    {
        await using var earlier = TestHost.Of<TCapability>(server, Stamps.Own, release, settings);
        await earlier.StartAsync();
        await earlier.StopAsync();
    }

    // The host's step 0's line, once the lease is had.
    private static Task<LogLine> StepZeroAsync(TestHost host) =>
        host.Log.WaitForAsync(line => line.EventId is _stepZeroApplied or _stepZeroNoChanges);

    private static Action<HostApplicationBuilder> BothCapabilities(Table first, Table second) =>
        builder =>
        {
            Release<IStepZeroFirstOfTwoStore>(first)(builder);
            Release<IStepZeroSecondOfTwoStore>(second)(builder);
            builder.AddCapability<StepZeroSecondOfTwo>();
        };

    // A second capability's database section, as TestHost writes the first's.
    private (string Key, string? Value)[] SectionOf(string capability) =>
    [
        (TestHost.DatabaseKey(capability, "Server"), server.Host),
        (TestHost.DatabaseKey(capability, "Port"), server.Port.ToString(System.Globalization.CultureInfo.InvariantCulture)),
        (TestHost.DatabaseKey(capability, "Authentication"), "Password"),
        (TestHost.DatabaseKey(capability, "Password"), PostgreSqlServer.Password),
        (TestHost.DatabaseKey(capability, "Ddl:Password"), PostgreSqlServer.Password),
    ];

    private static Task<List<string>> ConstraintAsync(TestDatabase database, string name) =>
        database.ColumnAsync($"SELECT conname FROM pg_catalog.pg_constraint WHERE conname = '{name}'");

    private static Table Owners()
    {
        var table = new Table($"{Schema}.owners");
        table.AddColumn("id", "uuid").AsPrimaryKey();
        return table;
    }

    private static void WithUniqueName(Table widgets) =>
        widgets.Indexes.Add(new IndexDefinition("ux_widgets_name") { Columns = ["name"], IsUnique = true });

    private static void WithNameCheck(Table widgets) =>
        widgets.CheckConstraints.Add(new TableCheckConstraint("ck_widgets_name", "length(name) > 0"));

    private static void WithOwner(Table widgets) => widgets.AddColumn("owner_id", "uuid");

    private static void WithOwnersKey(Table widgets) =>
        widgets.AddColumn("owner_id", "uuid").ForeignKeyTo($"{Schema}.owners", "id", "fk_widgets_owner");

    private static void WithEveryRestriction(Table widgets)
    {
        WithOwnersKey(widgets);
        WithUniqueName(widgets);
        WithNameCheck(widgets);
    }
}
