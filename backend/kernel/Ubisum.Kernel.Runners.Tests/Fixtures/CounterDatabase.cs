using System.Globalization;
using Marten;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

[assembly: AssemblyFixture(typeof(Ubisum.Kernel.Runners.Tests.CounterDatabase))]

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The capability the runner's tests run in; they keep apart by their own streams and IDs.</summary>
public interface ICounterStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "counter-one";
}

/// <summary>A row of the capability's own table, for the decisions that change rows.</summary>
public sealed record Tally(Guid CounterId, long Total);

/// <summary>A row of its second table.</summary>
public sealed record Note(Guid CounterId, string Text);

/// <summary>
/// The one capability's database, with its tables, on a PostgreSQL 18 of its own (<see cref="PostgreSqlServer"/>), for
/// the whole run.
/// </summary>
public sealed class CounterDatabase : IAsyncLifetime
{
    private readonly PostgreSqlServer _server = new();

    private TestDatabase? _database;

    private TestDatabase Database => _database!;

    public async ValueTask InitializeAsync()
    {
        await _server.InitializeAsync();
        _database = await _server.CreateCapabilityAsync("counter-one");
        await using var services = Services(new ServiceCollection().AddLogging());
        await Database.CreateTablesAsync(services.GetRequiredService<ICounterStore>());
        await GuaranteeTests<ICounterStore>.AddCommitFaultAsync(Database);
    }

    public ValueTask DisposeAsync() =>
        _server.DisposeAsync();

    /// <summary>The capability's store and its runner steps, over what the test registered (its log, its clock).</summary>
    public ServiceProvider Services(IServiceCollection services) =>
        services
            .AddCapabilityStore<ICounterStore>(Section(), DeclareStorage)
            .ConfigureMarten<ICounterStore>(GuaranteeTests<ICounterStore>.DeclareCounterIn)
            .AddInputRunner<ICounterStore>()
            .BuildServiceProvider();

    /// <summary>Ends a connection's backend, as a failover does, and waits until it is gone.</summary>
    public Task EndBackendAsync(int backend) =>
        ExecuteAsync($"select pg_terminate_backend({backend}, 10000)");

    /// <summary>Waits until the last thing the backend did is a commit; after a refused one it is a rollback.</summary>
    public Task WaitForCommitAsync(int backend) =>
        ExecuteAsync(
            $"""
             do $$ begin
                 while not exists (select from pg_stat_activity
                                   where pid = {backend} and state = 'idle' and query = 'COMMIT') loop
                     perform pg_sleep(0.01), pg_stat_clear_snapshot();
                 end loop;
             end $$
             """);

    /// <summary>
    /// Until the returned connection is disposed, whoever reads the capability's events waits. The lock is asked for
    /// again and again, never waited for: a waiting request holds back every later reader, so another test which handles
    /// one input inside another's open snapshot would wait for itself, unseen by PostgreSQL.
    /// </summary>
    public async Task<IAsyncDisposable> LockEventsAsync()
    {
        var admin = await Database.OpenAsAdminAsync();
        await Sql.ExecuteAsync(
            admin,
            """
            begin;
            do $$ begin
                loop
                    begin
                        lock table public.mt_events in access exclusive mode nowait;
                        return;
                    exception when lock_not_available then
                        perform pg_sleep(0.01);
                    end;
                end loop;
            end $$
            """);
        return admin;
    }

    /// <summary>Waits until the backend waits for a lock, then cuts it by PostgreSQL's function <paramref name="cut"/>.</summary>
    public Task CutWhenBlockedAsync(int backend, string cut) =>
        ExecuteAsync(
            $"""
             do $$ begin
                 while cardinality(pg_blocking_pids({backend})) = 0 loop perform pg_sleep(0.01); end loop;
                 perform {cut}({backend});
             end $$
             """);

    private static void DeclareStorage(StorageMap map)
    {
        map.Table<Tally>("tallies", t => t
            .KeyColumn("counter_id", row => row.CounterId)
            .Column("total", row => row.Total));
        map.Table<Note>("notes", t => t
            .KeyColumn("counter_id", row => row.CounterId)
            .Column("text", row => row.Text));
    }

    private IConfigurationSection Section() =>
        new ConfigurationBuilder()
            .AddInMemoryCollection(new Dictionary<string, string?>
            {
                ["Database:Server"] = _server.Host,
                ["Database:Port"] = _server.Port.ToString(CultureInfo.InvariantCulture),
                ["Database:Authentication"] = "Password",
                ["Database:Password"] = PostgreSqlServer.Password,
            })
            .Build()
            .GetSection("Database");

    private async Task ExecuteAsync(string sql)
    {
        await using var admin = await Database.OpenAsAdminAsync();
        await Sql.ExecuteAsync(admin, sql);
    }
}
