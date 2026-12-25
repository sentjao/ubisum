using JasperFx;
using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Wire;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The unit of work on PostgreSQL 18 (Kernel spec 5.2, 4.3 step 7): one <c>ExecuteAsync</c> begins, runs the work,
/// commits once and returns the outcome; real refusals and real conflicts as Marten 9.64.1 throws them.
/// </summary>
public sealed class UnitOfWorkExecutorTests(PostgreSqlServer server) : IAsyncLifetime
{
    private static readonly Guid _deviceId = new("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d");

    private readonly ListLogger<UnitOfWorkExecutor<IWorkStore>> _log = new();

    private ServiceProvider _provider = null!;

    private static CancellationToken CancellationToken => TestContext.Current.CancellationToken;

    private UnitOfWorkExecutor<IWorkStore> Executor => _provider.GetRequiredService<UnitOfWorkExecutor<IWorkStore>>();

    public async ValueTask InitializeAsync()
    {
        await server.CreateSharedCapabilityAsync<IWorkStore>(options =>
        {
            options.Schema.For<Note>();
            options.Events.AddEventType<NoteWritten>();
            options.Storage.ExtendedSchemaObjects.Add(KeysTable());
        });
        _provider = new ServiceCollection()
            .AddSingleton<ILogger<UnitOfWorkExecutor<IWorkStore>>>(_log)
            .AddCapabilityStore<IWorkStore>(server.Section())
            .BuildServiceProvider();
    }

    public ValueTask DisposeAsync() => _provider.DisposeAsync();

    [Fact]
    public async Task What_the_work_queues_is_committed_once_at_its_end()
    {
        var note = new Note(Guid.NewGuid(), "committed");

        var outcome = await Executor.ExecuteAsync(Input(), Store(note), CancellationToken);

        Assert.IsType<CommitOutcome.Committed>(outcome);
        Assert.Equal(note, await LoadAsync(note.Id));
        var line = Assert.Single(_log.Lines);
        Assert.Equal((LogLevel.Debug, 4200), (line.Level, line.EventId));
        Assert.Contains("work-one: input Ubisum.Kernel.Storage.Tests.Note ", line.Text, StringComparison.Ordinal);
    }

    [Fact]
    public async Task A_job_s_unit_of_work_commits_the_same_way()
    {
        var note = new Note(Guid.NewGuid(), "a job's");

        var outcome = await Executor.ExecuteAsync("retention", "notes", Store(note), CancellationToken);

        Assert.IsType<CommitOutcome.Committed>(outcome);
        Assert.Equal(note, await LoadAsync(note.Id));
        Assert.Contains("work-one: job retention on notes committed", Assert.Single(_log.Lines).Text, StringComparison.Ordinal);
    }

    [Fact]
    public async Task An_exception_from_the_work_passes_unchanged_and_nothing_is_written()
    {
        var note = new Note(Guid.NewGuid(), "never written");
        var bug = new InvalidOperationException("a bug in the decision");

        var thrown = await Assert.ThrowsAsync<InvalidOperationException>(() => Executor.ExecuteAsync(
            Input(),
            (unitOfWork, _) =>
            {
                unitOfWork.Session.Store(note);
                throw bug;
            },
            CancellationToken));

        Assert.Same(bug, thrown);
        Assert.Null(await LoadAsync(note.Id));
        Assert.Empty(_log.Lines);
    }

    [Fact]
    public async Task A_unit_of_work_inside_another_is_refused_and_the_outer_commits_nothing()
    {
        var note = new Note(Guid.NewGuid(), "outer");
        var inner = Input();

        var nested = await Assert.ThrowsAsync<NestedUnitOfWorkException>(() => Executor.ExecuteAsync(
            "timer-sweep",
            "due fires",
            async (unitOfWork, cancellationToken) =>
            {
                unitOfWork.Session.Store(note);
                await Executor.ExecuteAsync(inner, Store(new Note(Guid.NewGuid(), "inner")), cancellationToken);
            },
            CancellationToken));

        Assert.Equal("job timer-sweep on due fires", nested.Outer);
        Assert.Equal($"input Ubisum.Kernel.Storage.Tests.Note {inner.Id}", nested.Inner);
        Assert.Null(await LoadAsync(note.Id));
        Assert.IsType<CommitOutcome.Committed>(
            await Executor.ExecuteAsync(Input(), Store(new Note(Guid.NewGuid(), "after")), CancellationToken));
    }

    [Fact]
    public async Task A_document_inserted_twice_is_a_version_conflict_found_by_Marten_itself()
    {
        var note = new Note(Guid.NewGuid(), "inserted twice");
        await Executor.ExecuteAsync(Input(), Insert(note), CancellationToken);

        var outcome = await Executor.ExecuteAsync(Input(), Insert(note with { Text = "the twin" }), CancellationToken);

        var conflict = Assert.IsType<CommitOutcome.VersionConflict>(outcome);
        Assert.IsType<DocumentAlreadyExistsException>(conflict.Exception);
        Assert.Equal("inserted twice", (await LoadAsync(note.Id))!.Text);
    }

    [Fact]
    public async Task A_real_unique_violation_is_refused_with_the_server_s_refusal()
    {
        var key = Guid.NewGuid().ToString();
        var insert = Sql("insert into work_keys (key) values (?)", key);
        await Executor.ExecuteAsync(Input(), insert, CancellationToken);

        var outcome = await Executor.ExecuteAsync(Input(), insert, CancellationToken);

        var refused = Assert.IsType<CommitOutcome.Refused>(outcome);
        Assert.Equal(PostgresErrorCodes.UniqueViolation, refused.Server.SqlState);
        Assert.Equal("pkey_work_keys_key", refused.Server.ConstraintName);
        Assert.Equal("work_keys", refused.Server.TableName);
        Assert.Equal((LogLevel.Warning, 4202), (_log.Lines[^1].Level, _log.Lines[^1].EventId));
        Assert.Contains("(23505, constraint pkey_work_keys_key on work_keys)", _log.Lines[^1].Text, StringComparison.Ordinal);
    }

    [Fact]
    public async Task A_real_version_conflict_on_a_stream_is_a_version_conflict()
    {
        var stream = Guid.NewGuid();
        await Executor.ExecuteAsync(Input(), Start(stream), CancellationToken);

        var outcome = await Executor.ExecuteAsync(
            Input(),
            (unitOfWork, _) =>
            {
                unitOfWork.Session.Events.Append(stream, 5, new NoteWritten("on a stale version"));
                return Task.CompletedTask;
            },
            CancellationToken);

        Assert.IsType<CommitOutcome.VersionConflict>(outcome);
        Assert.Equal(1, (await StreamStateAsync(stream))!.Version);
        Assert.Equal((LogLevel.Information, 4201), (_log.Lines[^1].Level, _log.Lines[^1].EventId));
    }

    [Fact]
    public async Task A_stream_started_twice_is_a_version_conflict()
    {
        var stream = Guid.NewGuid();
        await Executor.ExecuteAsync(Input(), Start(stream), CancellationToken);

        var outcome = await Executor.ExecuteAsync(Input(), Start(stream), CancellationToken);

        Assert.IsType<CommitOutcome.VersionConflict>(outcome);
    }

    [Fact]
    public async Task A_budget_cancelled_at_the_commit_is_unknown_never_assumed_rolled_back()
    {
        var note = new Note(Guid.NewGuid(), "cancelled");
        using var cancellation = new CancellationTokenSource();
        await cancellation.CancelAsync();

        var outcome = await Executor.ExecuteAsync(Input(), Store(note), cancellation.Token);

        Assert.IsType<CommitOutcome.Unknown>(outcome);
        Assert.Equal((LogLevel.Warning, 4203), (_log.Lines[^1].Level, _log.Lines[^1].EventId));
    }

    [Fact]
    public async Task A_snapshot_sees_the_database_as_of_its_first_read_and_writes_nothing()
    {
        var (first, second) = (Guid.NewGuid(), Guid.NewGuid());
        await Executor.ExecuteAsync(Input(), Append(first, 0), CancellationToken);
        await using var snapshot = await _provider.GetRequiredService<StateSnapshots<IWorkStore>>().OpenAsync(CancellationToken);

        var before = await snapshot.LoadStreamAsync(first, CancellationToken);
        Assert.IsType<CommitOutcome.Committed>(await Executor.ExecuteAsync(Input(), Append(first, 1), CancellationToken));
        Assert.IsType<CommitOutcome.Committed>(await Executor.ExecuteAsync(Input(), Append(second, 0), CancellationToken));

        Assert.Equal((1, 1), (before.Version, before.Events.Count));
        Assert.Equal(1, (await snapshot.LoadStreamAsync(first, CancellationToken)).Version);
        Assert.Equal(0, (await snapshot.LoadStreamAsync(second, CancellationToken)).Version);
        await using var write = new NpgsqlCommand("insert into work_keys (key) values ('never')", snapshot.Connection);
        var refused = await Assert.ThrowsAsync<PostgresException>(() => write.ExecuteNonQueryAsync(CancellationToken));
        Assert.Equal(PostgresErrorCodes.ReadOnlySqlTransaction, refused.SqlState);
    }

    [Theory]
    [InlineData(1, true)]
    [InlineData(0, false)]
    [InlineData(2, false)]
    public async Task A_stream_read_and_not_written_is_confirmed_at_the_commit(long loaded, bool committed)
    {
        var stream = Guid.NewGuid();
        await Executor.ExecuteAsync(Input(), Append(stream, 0), CancellationToken);

        var outcome = await Executor.ExecuteAsync(
            Input(),
            (unitOfWork, _) =>
            {
                unitOfWork.ConfirmVersion(stream, loaded);
                return Task.CompletedTask;
            },
            CancellationToken);

        Assert.Equal(committed, outcome is CommitOutcome.Committed);
        Assert.Equal(!committed, outcome is CommitOutcome.VersionConflict);
        Assert.Equal(1, (await StreamStateAsync(stream))!.Version);
    }

    [Fact]
    public void The_executor_is_registered_with_the_store() =>
        Assert.Same(Executor, _provider.GetRequiredService<UnitOfWorkExecutor<IWorkStore>>());

    private static Message<Note> Input()
    {
        var id = Ids.DeviceItem(_deviceId, (uint)Random.Shared.Next());
        return new Message<Note>(id, id, id, DateTimeOffset.UtcNow, new Actor.Device(_deviceId), new Note(id.Value, "input"));
    }

    private static Func<UnitOfWork, CancellationToken, Task> Store(Note note) =>
        (unitOfWork, _) =>
        {
            unitOfWork.Session.Store(note);
            return Task.CompletedTask;
        };

    private static Func<UnitOfWork, CancellationToken, Task> Insert(Note note) =>
        (unitOfWork, _) =>
        {
            unitOfWork.Session.Insert(note);
            return Task.CompletedTask;
        };

    private static Func<UnitOfWork, CancellationToken, Task> Sql(string sql, string value) =>
        (unitOfWork, _) =>
        {
            unitOfWork.Session.QueueSqlCommand(sql, value);
            return Task.CompletedTask;
        };

    private static Func<UnitOfWork, CancellationToken, Task> Start(Guid stream) =>
        (unitOfWork, _) =>
        {
            unitOfWork.Session.Events.StartStream(stream, new NoteWritten("the first"));
            return Task.CompletedTask;
        };

    private static Func<UnitOfWork, CancellationToken, Task> Append(Guid stream, long loadedVersion) =>
        (unitOfWork, _) =>
        {
            unitOfWork.Append(stream, loadedVersion, [new NoteWritten("the runner's")]);
            return Task.CompletedTask;
        };

    /// <summary>A table of the owner's own, written by SQL: the server's refusal comes as is.</summary>
    private static Table KeysTable()
    {
        var keys = new Table("work_keys");
        keys.AddColumn<string>("key").AsPrimaryKey();
        return keys;
    }

    private async Task<Note?> LoadAsync(Guid id)
    {
        await using var session = _provider.GetRequiredService<IWorkStore>().QuerySession();
        return await session.LoadAsync<Note>(id, CancellationToken);
    }

    private async Task<JasperFx.Events.StreamState?> StreamStateAsync(Guid stream)
    {
        await using var session = _provider.GetRequiredService<IWorkStore>().QuerySession();
        return await session.Events.FetchStreamStateAsync(stream, CancellationToken);
    }
}
