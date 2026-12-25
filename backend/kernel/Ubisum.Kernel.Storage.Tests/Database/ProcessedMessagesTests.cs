using System.Data;
using System.Security.Cryptography;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Time.Testing;
using Npgsql;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The processed table on PostgreSQL 18 (Kernel spec 4.3 steps 0, 1, 6, 7; 4.5): the row goes in with the decision's
/// one commit, is read in the state's snapshot, and a twin's commit is refused by its key.
/// </summary>
public sealed class ProcessedMessagesTests(PostgreSqlServer server) : IAsyncLifetime
{
    private static readonly Guid _personId = new("9e8d7c6b-5a49-4b38-a271-6f5e4d3c2b1a");

    private static readonly DateTimeOffset _now = new(2026, 12, 19, 18, 0, 0, 250, TimeSpan.Zero);

    private readonly FakeTimeProvider _time = new(_now);

    private ServiceProvider _provider = null!;

    private static CancellationToken CancellationToken => TestContext.Current.CancellationToken;

    private UnitOfWorkExecutor<IProcessedStore> Executor =>
        _provider.GetRequiredService<UnitOfWorkExecutor<IProcessedStore>>();

    private ProcessedMessages<IProcessedStore> Processed =>
        _provider.GetRequiredService<ProcessedMessages<IProcessedStore>>();

    public async ValueTask InitializeAsync()
    {
        await server.CreateSharedCapabilityAsync<IProcessedStore>(options => options.Schema.For<Note>());
        _provider = new ServiceCollection()
            .AddLogging()
            .AddSingleton<TimeProvider>(_time)
            .AddCapabilityStore<IProcessedStore>(server.Section())
            .BuildServiceProvider();
    }

    public ValueTask DisposeAsync() => _provider.DisposeAsync();

    [Fact]
    public async Task The_row_is_written_with_the_decision_s_commit()
    {
        var input = OwnerAction(SHA256.HashData("""{"decision":"Stolen"}"""u8));
        var note = new Note(Guid.NewGuid(), "the decision's");

        var outcome = await Executor.ExecuteAsync(input, Decide(input, note), CancellationToken);

        Assert.IsType<CommitOutcome.Committed>(outcome);
        var row = await ReadAsync(input.Id);
        Assert.Equal(
            new ProcessedRow(input.Id, "incident-13", typeof(Note).FullName!, null, "person", _personId, input.ReceivedAt, _now),
            row! with { BodyHash = null });
        Assert.Equal(input.RequestHash, row.BodyHash);
        Assert.Equal(ProcessedCheck.AlreadyDone, ProcessedRow.Check(row, input));
    }

    [Fact]
    public async Task A_fact_from_the_system_is_written_without_a_hash_or_an_actor_s_id()
    {
        var id = Ids.TimerFire(Guid.NewGuid());
        var input = new Message<Note>(id, id, id, _now.AddSeconds(-1), Actor.System.Instance, new Note(id.Value, "fired"));

        await Executor.ExecuteAsync(input, Decide(input), CancellationToken);

        var row = await ReadAsync(input.Id);
        Assert.Equal(("system", null, null), (row!.ActorType, row.ActorId, row.BodyHash));
        Assert.Equal(ProcessedCheck.AlreadyDone, ProcessedRow.Check(row, input));
    }

    [Fact]
    public async Task No_row_is_written_when_the_work_throws()
    {
        var input = OwnerAction(bodyHash: null);

        await Assert.ThrowsAsync<InvalidOperationException>(() => Executor.ExecuteAsync(
            input,
            (unitOfWork, _) =>
            {
                Processed.Record(unitOfWork, input, "incident-13");
                throw new InvalidOperationException("a bug in the decision");
            },
            CancellationToken));

        Assert.Null(await ReadAsync(input.Id));
    }

    [Fact]
    public async Task A_twin_s_commit_is_refused_by_the_key_and_nothing_of_it_is_written()
    {
        var input = OwnerAction(SHA256.HashData("""{"decision":"ItsMe"}"""u8));
        var winner = new Note(Guid.NewGuid(), "the winner's");
        var twin = new Note(Guid.NewGuid(), "the twin's");
        await Executor.ExecuteAsync(input, Decide(input, winner), CancellationToken);

        var outcome = await Executor.ExecuteAsync(input, Decide(input, twin), CancellationToken);

        var refused = Assert.IsType<CommitOutcome.Refused>(outcome);
        Assert.True(ProcessedRow.IsTwin(refused));
        Assert.Equal("public", refused.Server.SchemaName);
        Assert.Null(await LoadAsync(twin.Id));
        Assert.Equal(ProcessedCheck.AlreadyDone, ProcessedRow.Check(await ReadAsync(input.Id), input));
    }

    [Fact]
    public async Task The_same_key_with_another_body_reads_as_the_key_reused()
    {
        var first = OwnerAction(SHA256.HashData("""{"decision":"Stolen"}"""u8), key: "tap-reused");
        await Executor.ExecuteAsync(first, Decide(first), CancellationToken);
        var second = first with { RequestHash = SHA256.HashData("""{"decision":"ItsMe"}"""u8) };

        Assert.Equal(ProcessedCheck.KeyReused, ProcessedRow.Check(await ReadAsync(first.Id), second));
    }

    [Fact]
    public async Task The_row_is_read_inside_the_state_s_read_only_snapshot()
    {
        var input = OwnerAction(bodyHash: null);
        var absent = OwnerAction(bodyHash: null);
        await Executor.ExecuteAsync(input, Decide(input), CancellationToken);
        var dataSource = _provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(IProcessedStore)).Pooled;
        await using var connection = await dataSource.OpenConnectionAsync(CancellationToken);
        await using var snapshot = await connection.BeginTransactionAsync(IsolationLevel.RepeatableRead, CancellationToken);
        await using (var readOnly = new NpgsqlCommand("set transaction read only", connection, snapshot))
        {
            await readOnly.ExecuteNonQueryAsync(CancellationToken);
        }

        var row = await Processed.ReadAsync(connection, input.Id, CancellationToken);
        var none = await Processed.ReadAsync(connection, absent.Id, CancellationToken);

        Assert.Equal(input.Id, row?.Id);
        Assert.Null(none);
        await snapshot.CommitAsync(CancellationToken);
    }

    [Fact]
    public void One_processed_table_per_capability_is_registered_with_its_store() =>
        Assert.Same(Processed, _provider.GetRequiredService<ProcessedMessages<IProcessedStore>>());

    private static Message<Note> OwnerAction(byte[]? bodyHash, string? key = null)
    {
        var id = Ids.OwnerAction(_personId, key ?? Guid.NewGuid().ToString("N"));
        return new Message<Note>(id, id, id, _now.AddMilliseconds(-300), new Actor.Person(_personId), new Note(id.Value, "a tap"))
        {
            RequestHash = bodyHash,
        };
    }

    /// <summary>A decision as the runner makes it: its writes and the input's row, in one unit of work.</summary>
    private Func<UnitOfWork, CancellationToken, Task> Decide(Message<Note> input, Note? write = null) =>
        (unitOfWork, _) =>
        {
            if (write is not null)
            {
                unitOfWork.Session.Store(write);
            }

            Processed.Record(unitOfWork, input, "incident-13");
            return Task.CompletedTask;
        };

    private async Task<ProcessedRow?> ReadAsync(MessageId id)
    {
        var dataSource = _provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(IProcessedStore)).Pooled;
        await using var connection = await dataSource.OpenConnectionAsync(CancellationToken);
        return await Processed.ReadAsync(connection, id, CancellationToken);
    }

    private async Task<Note?> LoadAsync(Guid id)
    {
        await using var session = _provider.GetRequiredService<IProcessedStore>().QuerySession();
        return await session.LoadAsync<Note>(id, CancellationToken);
    }
}
