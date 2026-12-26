using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Moq;
using Npgsql;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;
using Weasel.Postgresql.Tables;
using static Ubisum.Kernel.Hosting.Tests.MigrationModel;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The start's migration in a real Generic Host on PostgreSQL 18 (Kernel spec 11.1, 11.2; plan row 1.12b, point 6; the
/// author, 20.12): the first and a second start, each row of the sorting table, two starts at once and a held lock, a
/// newer generation, a rollback, the DDL identity's token. A "release" is the model a host starts with; an earlier one
/// is started and stopped first.
/// </summary>
public sealed class StartMigrationTests(PostgreSqlServer server)
{
    private const int _migrated = 4320;
    private const int _noChanges = 4321;
    private const int _waiting = 4322;
    private const int _leftForStepZero = 4323;
    private const int _changeSkipped = 4324;
    private const int _differenceSkipped = 4325;

    private static CancellationToken Cancellation => TestContext.Current.CancellationToken;

    [Fact]
    public async Task The_first_start_creates_everything_as_the_DDL_role_and_the_runtime_role_reads_and_writes_it()
    {
        var database = await server.CreateCapabilityAsync("first-start");
        await using var host = TestHost.Of<FirstStart>(
            server,
            Stamps.Own,
            before: ReleaseWithDocument<IFirstStartStore>(Widgets(), WidgetNumbers(), WidgetCount(1)));

        await host.StartAsync();

        Assert.Single(host.Log.Lines, line => line is { EventId: _migrated, Level: LogLevel.Information });
        Assert.DoesNotContain(host.Log.Lines, line => line.EventId is _noChanges or _changeSkipped or _leftForStepZero);
        Assert.Equal(
            ["id_first_start_ddl"],
            (await database.ColumnAsync(
                "SELECT DISTINCT tableowner FROM pg_catalog.pg_tables " +
                "WHERE tablename IN ('widgets', 'visits', 'kernel_processed_messages', 'mt_doc_gadget')")));
        await using var runtime = await database.OpenAsRuntimeRoleAsync();
        await Sql.ExecuteAsync(runtime, $"INSERT INTO {Schema}.widgets (id, name) VALUES (gen_random_uuid(), 'first')");
        Assert.Equal(["first"], await Sql.ColumnAsync(runtime, $"SELECT name FROM {Schema}.widgets"));
        Assert.Equal(["1"], await Sql.ColumnAsync(runtime, $"SELECT nextval('{Schema}.widget_numbers')::text"));
        Assert.Equal(["1"], await Sql.ColumnAsync(runtime, $"SELECT {Schema}.widget_count()::text"));
        Assert.Equal(["0"], await Sql.ColumnAsync(runtime, "SELECT count(*)::text FROM kernel_processed_messages"));
        await Sql.ExecuteAsync(runtime, "INSERT INTO visits (id, visitor) VALUES (gen_random_uuid(), 'first')");
        Assert.Equal(["first"], await Sql.ColumnAsync(runtime, "SELECT visitor FROM visits"));
        await AssertTheStoreWritesAndReadsAsync(host.Host.Services.GetRequiredService<IFirstStartStore>());
    }

    [Fact]
    public async Task A_second_start_of_the_same_release_has_no_changes()
    {
        await server.CreateCapabilityAsync("second-start");
        await StartAndStopAsync<SecondStart>(ReleaseWithDocument<ISecondStartStore>(Widgets(), WidgetNumbers(), WidgetCount(1)));
        await using var host = TestHost.Of<SecondStart>(
            server,
            Stamps.Own,
            before: ReleaseWithDocument<ISecondStartStore>(Widgets(), WidgetNumbers(), WidgetCount(1)));

        await host.StartAsync();

        Assert.Single(host.Log.Lines, line => line is { EventId: _noChanges, Level: LogLevel.Information });
        Assert.DoesNotContain(host.Log.Lines, line => line.EventId is _migrated or _changeSkipped or _leftForStepZero or _differenceSkipped);
    }

    [Fact]
    public async Task A_column_removed_from_the_model_stays_with_an_Information_line()
    {
        var database = await server.CreateCapabilityAsync("removed-column");
        await StartAndStopAsync<RemovedColumn>(Release<IRemovedColumnStore>(Widgets(table => table.AddColumn("colour", "text"))));
        await using var host = TestHost.Of<RemovedColumn>(server, Stamps.Own, before: Release<IRemovedColumnStore>(Widgets()));

        await host.StartAsync();

        Assert.Single(host.Log.Lines, line => line is { EventId: _differenceSkipped, Level: LogLevel.Information } &&
                                              line.Text.Contains("\"colour\" is not in the model", StringComparison.Ordinal));
        Assert.Contains("colour", await ColumnsOfWidgetsAsync(database));
        Assert.Contains(host.Log.Lines, line => line.EventId == _noChanges);
    }

    [Fact]
    public async Task A_nullable_column_added_to_the_model_is_added()
    {
        var database = await server.CreateCapabilityAsync("added-column");
        await StartAndStopAsync<AddedColumn>(Release<IAddedColumnStore>(Widgets()));
        await using var host = TestHost.Of<AddedColumn>(
            server,
            Stamps.Own,
            before: Release<IAddedColumnStore>(Widgets(table => table.AddColumn("colour", "text"))));

        await host.StartAsync();

        Assert.Contains("colour", await ColumnsOfWidgetsAsync(database));
        Assert.Contains(host.Log.Lines, line => line.EventId == _migrated && line.Text.EndsWith("migrated: 1 changes", StringComparison.Ordinal));
    }

    [Fact]
    public async Task A_unique_index_added_to_an_existing_table_is_left_for_step_zero()
    {
        var database = await server.CreateCapabilityAsync("unique-index");
        await StartAndStopAsync<UniqueIndex>(Release<IUniqueIndexStore>(Widgets()));
        await using var host = TestHost.Of<UniqueIndex>(
            server,
            Stamps.Own,
            before: NoSteps<UniqueIndex>.With(Release<IUniqueIndexStore>(Widgets(table =>
                table.Indexes.Add(new IndexDefinition("ux_widgets_name") { Columns = ["name"], IsUnique = true })))));

        await host.StartAsync();

        Assert.Single(host.Log.Lines, line => line is { EventId: _leftForStepZero, Level: LogLevel.Information } &&
                                              line.Text.Contains("ux_widgets_name", StringComparison.Ordinal));
        Assert.Empty(await database.ColumnAsync("SELECT indexname FROM pg_catalog.pg_indexes WHERE indexname = 'ux_widgets_name'"));
    }

    [Fact]
    public async Task A_changed_function_is_not_replaced_and_is_left_for_step_zero()
    {
        var database = await server.CreateCapabilityAsync("changed-function");
        await StartAndStopAsync<ChangedFunction>(Release<IChangedFunctionStore>(WidgetCount(1)));
        await using var host = TestHost.Of<ChangedFunction>(
            server,
            Stamps.Own,
            before: NoSteps<ChangedFunction>.With(Release<IChangedFunctionStore>(WidgetCount(2))));

        await host.StartAsync();

        Assert.Single(host.Log.Lines, line => line is { EventId: _leftForStepZero, Level: LogLevel.Information } &&
                                              line.Text.Contains("widget_count: the function changed", StringComparison.Ordinal));
        Assert.Equal(["1"], await database.ColumnAsync($"SELECT {Schema}.widget_count()::text"));
    }

    [Fact]
    public async Task A_NOT_NULL_column_without_a_default_refuses_the_start_naming_it_and_changes_nothing()
    {
        var database = await server.CreateCapabilityAsync("not-null-column");
        await StartAndStopAsync<NotNullColumn>(Release<INotNullColumnStore>(Widgets()));
        await using var host = TestHost.Of<NotNullColumn>(
            server,
            Stamps.Own,
            before: Release<INotNullColumnStore>(Widgets(table =>
            {
                table.AddColumn("colour", "text");
                table.AddColumn("weight", "integer").NotNull();
            })));

        var refused = await Assert.ThrowsAsync<StartRefusedException>(host.StartAsync);

        Assert.Contains("the new column \"weight\" is NOT NULL without a default", refused.Message, StringComparison.Ordinal);
        Assert.Contains(host.Log.Lines, line => line is { EventId: 4301, Level: LogLevel.Critical });
        Assert.Equal(["id", "name"], await ColumnsOfWidgetsAsync(database));
        await database.WaitUntilNoSessionAsync();
    }

    [Fact]
    public async Task A_changed_column_type_and_a_changed_index_are_skipped_with_a_Warning()
    {
        var database = await server.CreateCapabilityAsync("changed-column");
        await StartAndStopAsync<ChangedColumn>(Release<IChangedColumnStore>(Widgets(table =>
            table.Indexes.Add(new IndexDefinition("ix_widgets_name") { Columns = ["name"] }))));
        await using var host = TestHost.Of<ChangedColumn>(
            server,
            Stamps.Own,
            before: Release<IChangedColumnStore>(Widgets(table =>
            {
                table.ColumnFor("name")!.Type = "varchar(40)";
                table.Indexes.Add(new IndexDefinition("ix_widgets_name") { Columns = ["name", "id"] });
            })));

        await host.StartAsync();

        Assert.Equal(
            [
                $"changed-column: {Schema}.widgets: the column \"name\" changed: text in the database, varchar(40) in the " +
                "model: skipped; a change goes under a new name (Kernel spec 11.1)",
                $"changed-column: {Schema}.widgets: the index \"ix_widgets_name\" changed: skipped; a change goes under a " +
                "new name (Kernel spec 11.1)",
            ],
            host.Log.Lines.Where(line => line is { EventId: _changeSkipped, Level: LogLevel.Warning }).Select(line => line.Text));
        Assert.Equal(
            ["text"],
            await database.ColumnAsync(
                $"SELECT data_type FROM information_schema.columns WHERE table_schema = '{Schema}' AND column_name = 'name'"));
    }

    [Fact]
    public async Task Of_two_starts_at_once_one_migrates_and_the_other_finds_no_changes()
    {
        await server.CreateCapabilityAsync("two-starts");
        await using var a = TestHost.Of<TwoStarts>(server, Stamps.Own, before: Release<ITwoStartsStore>(Widgets()));
        await using var b = TestHost.Of<TwoStarts>(server, Stamps.Own, before: Release<ITwoStartsStore>(Widgets()));

        await Task.WhenAll(a.StartAsync(), b.StartAsync());

        var lines = a.Log.Lines.Concat(b.Log.Lines).ToList();
        Assert.Single(lines, line => line.EventId == _migrated);
        Assert.Single(lines, line => line.EventId == _noChanges);
    }

    [Fact]
    public async Task A_start_waits_for_a_lock_held_longer_than_the_lock_timeout_and_then_migrates()
    {
        var database = await server.CreateCapabilityAsync("held-lock");
        await using var holder = await database.OpenAsAdminAsync();
        await TakeTheMigrationLockAsync(holder);
        await using var host = TestHost.Of<HeldLock>(server, Stamps.Own, before: Release<IHeldLockStore>(Widgets()));

        var start = host.StartAsync();
        await host.Log.WaitForAsync(line => line is { EventId: _waiting, Level: LogLevel.Information });
        Assert.False(start.IsCompleted);
        await Sql.ExecuteAsync(holder, $"SELECT pg_advisory_unlock({AdvisoryLockKeys.Migration})");
        await start;

        Assert.Single(host.Log.Lines, line => line.EventId == _migrated);
        Assert.Contains("name", await ColumnsOfWidgetsAsync(database));
    }

    [Fact]
    public async Task A_generation_made_current_while_the_start_waited_for_the_lock_refuses_it_and_nothing_changes()
    {
        var database = await server.CreateCapabilityAsync("newer-generation");
        await using var holder = await database.OpenAsAdminAsync();
        await TakeTheMigrationLockAsync(holder);
        await using var host = TestHost.Of<NewerGeneration>(server, Stamps.Own, before: Release<INewerGenerationStore>(Widgets()));

        var start = host.StartAsync();
        await host.Log.WaitForAsync(line => line.EventId == _waiting);
        await database.RecordAsync(Stamps.Newer, "Activating");
        await Sql.ExecuteAsync(holder, $"SELECT pg_advisory_unlock({AdvisoryLockKeys.Migration})");
        var refused = await Assert.ThrowsAsync<StartRefusedException>(() => start);

        Assert.Equal(
            $"a newer generation is current ({Stamps.Newer} Activating): the stamp {Stamps.Own} changes nothing in the schema",
            refused.Message);
        Assert.Empty(await TablesAsync(database));
        Assert.Contains(host.Log.Lines, line => line is { EventId: 4301, Level: LogLevel.Critical });
    }

    [Fact]
    public async Task A_failing_statement_rolls_back_the_whole_migration()
    {
        var database = await server.CreateCapabilityAsync("rolled-back");
        await database.ExecuteAsDdlRoleAsync($"CREATE SCHEMA {Schema}; CREATE SEQUENCE {Schema}.ix_clash");
        await using var host = TestHost.Of<RolledBack>(
            server,
            Stamps.Own,
            before: Release<IRolledBackStore>(Widgets(table =>
                table.Indexes.Add(new IndexDefinition("ix_clash") { Columns = ["name"] }))));

        var failed = await Assert.ThrowsAsync<InvalidOperationException>(host.StartAsync);

        Assert.Equal(
            $"rolled-back: the start's migration failed at {Schema}.widgets: the new table; none of it is applied",
            failed.Message);
        Assert.Equal("42P07", Assert.IsType<PostgresException>(failed.InnerException).SqlState);
        Assert.Empty(await TablesAsync(database));
        await database.WaitUntilNoSessionAsync();
    }

    [Fact]
    public async Task In_the_EntraToken_mode_the_DDL_connection_takes_the_DDL_identitys_token()
    {
        var database = await server.CreateCapabilityAsync("entra-migration");
        var runtime = Credentials.Giving(PostgreSqlServer.Password);
        var ddl = Credentials.Giving(PostgreSqlServer.Password);
        var credentials = new Mock<IDatabaseCredentials>(MockBehavior.Strict);
        credentials.Setup(c => c.For("client-runtime")).Returns(runtime.Object);
        credentials.Setup(c => c.For("client-ddl")).Returns(ddl.Object);
        await using var host = TestHost.Of<EntraMigration>(
            server,
            Stamps.Own,
            before: builder =>
            {
                builder.Services.AddSingleton(credentials.Object);
                Release<IEntraMigrationStore>(Widgets())(builder);
            },
            settings:
            [
                (TestHost.DatabaseKey("entra-migration", "Authentication"), null),
                (TestHost.DatabaseKey("entra-migration", "Password"), null),
                (TestHost.DatabaseKey("entra-migration", "Ddl:Password"), null),
                (TestHost.DatabaseKey("entra-migration", "ClientId"), "client-runtime"),
                (TestHost.DatabaseKey("entra-migration", "Ddl:ClientId"), "client-ddl"),
            ]);

        await host.StartAsync();

        ddl.Verify(c => c.GetTokenAsync(It.IsAny<Azure.Core.TokenRequestContext>(), It.IsAny<CancellationToken>()), Times.Once);
        runtime.Verify(c => c.GetTokenAsync(It.IsAny<Azure.Core.TokenRequestContext>(), It.IsAny<CancellationToken>()), Times.Once);
        Assert.Equal(["id_entra_migration_ddl"], await database.ColumnAsync("SELECT tableowner FROM pg_catalog.pg_tables WHERE tablename = 'widgets'"));
    }

    // An earlier release: its host started, migrated, and stopped.
    private async Task StartAndStopAsync<TCapability>(Action<Microsoft.Extensions.Hosting.HostApplicationBuilder> release)
        where TCapability : Capability, new()
    {
        await using var earlier = TestHost.Of<TCapability>(server, Stamps.Own, before: release);
        await earlier.StartAsync();
        await earlier.StopAsync();
    }

    private static async Task TakeTheMigrationLockAsync(NpgsqlConnection holder) =>
        await Sql.ExecuteAsync(holder, $"SELECT pg_advisory_lock({AdvisoryLockKeys.Migration})");

    private static Task<List<string>> ColumnsOfWidgetsAsync(TestDatabase database) =>
        database.ColumnAsync(
            "SELECT column_name FROM information_schema.columns " +
            $"WHERE table_schema = '{Schema}' AND table_name = 'widgets' ORDER BY ordinal_position");

    // Every table but the roles step's.
    private static Task<List<string>> TablesAsync(TestDatabase database) =>
        database.ColumnAsync(
            "SELECT schemaname || '.' || tablename FROM pg_catalog.pg_tables " +
            "WHERE schemaname NOT IN ('pg_catalog', 'information_schema', 'kernel')");

    private static async Task AssertTheStoreWritesAndReadsAsync(IDocumentStore store)
    {
        var gadget = new Gadget { Id = Guid.NewGuid(), Name = "first" };
        await using (var session = store.LightweightSession())
        {
            session.Store(gadget);
            await session.SaveChangesAsync(Cancellation);
        }

        await using var query = store.QuerySession();
        Assert.Equal("first", (await query.LoadAsync<Gadget>(gadget.Id, Cancellation))?.Name);
    }
}
