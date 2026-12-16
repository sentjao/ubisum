using Microsoft.Extensions.Logging;
using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The lease's connection on a real PostgreSQL 18 (Kernel spec 4.11, the lease, items 2 and 6): its own settings over
/// the configured string, and the opening retried on a real "too many clients", never on a real wrong password.
/// </summary>
public sealed class LeaseConnectionSourceTests(PostgreSqlServer server)
{
    private static readonly ProcessIdentity Identity = ProcessIdentity.Of("cap", 0x1234abcd, "replica-1");

    [Fact]
    public void The_configured_string_cannot_change_the_leases_own_settings()
    {
        var configured = "Host=db;Database=d;Username=u;Pooling=true;Timeout=15;Application Name=other;Enlist=true";

        var lease = new NpgsqlConnectionStringBuilder(new LeaseConnectionSource(configured, Identity).ConnectionString);

        Assert.Equal(
            (false, Identity.Value, 2, false),
            (lease.Pooling, lease.ApplicationName, lease.Timeout, lease.Enlist));
    }

    [Fact]
    public async Task The_session_carries_the_process_identity()
    {
        var capability = await server.CreateCapabilityAsync();

        await using var lease = await new LeaseConnectionSource(capability.RuntimeConnectionString, Identity)
            .OpenAsync(TestContext.Current.CancellationToken);

        Assert.Equal([Identity.Value], await Sql.ColumnAsync(lease, "SELECT current_setting('application_name')"));
    }

    [Fact]
    public async Task A_wrong_password_ends_the_start_at_once()
    {
        var capability = await server.CreateCapabilityAsync();
        var wrong = new NpgsqlConnectionStringBuilder(capability.RuntimeConnectionString) { Password = "wrong" };
        var log = new ListLogger();

        var failed = await Assert.ThrowsAsync<PostgresException>(
            () => Opener(wrong.ConnectionString, log).OpenAsync(TestContext.Current.CancellationToken));

        Assert.Equal("28P01", failed.SqlState);
        Assert.Empty(log.Lines);
    }

    [Fact]
    public async Task Too_many_connections_is_retried_until_the_occupier_leaves()
    {
        var capability = await server.CreateCapabilityAsync();
        await using (var admin = await capability.OpenAsAdminAsync())
        {
            await Sql.ExecuteAsync(admin, $"ALTER ROLE {capability.RuntimeRole} CONNECTION LIMIT 1");
        }

        var log = new ListLogger();
        var occupier = await capability.OpenAsRuntimeAsync();
        var opening = Opener(capability.RuntimeConnectionString, log).OpenAsync(TestContext.Current.CancellationToken);
        await WaitUntilAsync(() => log.Lines.Count > 0);

        await occupier.DisposeAsync();
        await using var lease = await opening.WaitAsync(
            TimeSpan.FromSeconds(10),
            TestContext.Current.CancellationToken);

        Assert.Equal(System.Data.ConnectionState.Open, lease.State);
        var refused = log.Lines[0];
        Assert.Equal((LogLevel.Warning, 4160), (refused.Level, refused.EventId));
        Assert.Contains("(53300: too many connections for role", refused.Text);
        Assert.Equal((LogLevel.Information, 4161), (log.Lines[^1].Level, log.Lines[^1].EventId));
    }

    private static LeaseConnectionOpener Opener(string runtimeConnectionString, ListLogger log) =>
        new(
            new LeaseConnectionSource(runtimeConnectionString, Identity),
            log,
            TimeProvider.System,
            new Random());

    private static async Task WaitUntilAsync(Func<bool> done)
    {
        var deadline = DateTime.UtcNow.AddSeconds(10);
        while (!done())
        {
            Assert.True(DateTime.UtcNow < deadline, "the awaited condition did not come within 10 s");
            await Task.Delay(TimeSpan.FromMilliseconds(20), TestContext.Current.CancellationToken);
        }
    }
}
