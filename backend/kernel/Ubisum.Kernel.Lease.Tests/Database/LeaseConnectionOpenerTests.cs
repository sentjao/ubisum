using System.Text.RegularExpressions;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The lease's connection opened on a real PostgreSQL 18 (Kernel spec 4.11, the lease, items 2 and 6): its own
/// settings over the configured string, and the opening retried by Polly on a real "too many clients", never on a real
/// wrong password.
/// </summary>
public sealed class LeaseConnectionOpenerTests(PostgreSqlServer server)
{
    private static readonly ProcessIdentity _identity = ProcessIdentity.Of("cap", 0x1234abcd, "replica-1");

    private static CancellationToken Token => TestContext.Current.CancellationToken;

    [Fact]
    public async Task The_session_carries_the_process_identity()
    {
        var capability = await server.CreateCapabilityAsync();
        var log = new ListLogger();

        await using var lease = await Opener(capability.RuntimeConnectionString, log).OpenAsync(Token);

        Assert.Equal([_identity.Value], await Sql.ColumnAsync(lease, "SELECT current_setting('application_name')"));
        Assert.Empty(log.Lines);
    }

    [Fact]
    public async Task A_wrong_password_ends_the_start_at_once()
    {
        var capability = await server.CreateCapabilityAsync();
        var wrong = new NpgsqlConnectionStringBuilder(capability.RuntimeConnectionString) { Password = "wrong" };
        var log = new ListLogger();

        var failed = await Assert.ThrowsAsync<PostgresException>(
            () => Opener(wrong.ConnectionString, log).OpenAsync(Token));

        Assert.Equal("28P01", failed.SqlState);
        Assert.Empty(log.Lines);
    }

    [Fact]
    public async Task Too_many_connections_is_retried_until_the_occupier_leaves_and_logged_once_with_its_exception()
    {
        var capability = await server.CreateCapabilityAsync();
        await LimitToOneConnectionAsync(capability);
        var log = new ListLogger();
        var occupier = await capability.OpenAsRuntimeAsync();
        var opening = Opener(capability.RuntimeConnectionString, log).OpenAsync(Token);

        // Long enough for two pauses at least (750–1250 ms each): three refusals, one line.
        await Task.Delay(TimeSpan.FromMilliseconds(2600), Token);
        await occupier.DisposeAsync();
        await using var lease = await opening.WaitAsync(TimeSpan.FromSeconds(10), Token);

        Assert.Equal(System.Data.ConnectionState.Open, lease.State);
        Assert.Equal(
            [(LogLevel.Warning, 4160), (LogLevel.Information, 4161)],
            log.Lines.Select(line => (line.Level, line.EventId)));
        var refused = Assert.IsType<PostgresException>(log.Lines[0].Exception);
        Assert.Equal("53300", refused.SqlState);
        Assert.Contains("The lease: attempt 1, its connection could not be opened", log.Lines[0].Text);
        var opened = Regex.Match(log.Lines[1].Text, "opened at attempt (?<attempt>[0-9]+)$");
        Assert.True(int.Parse(opened.Groups["attempt"].Value) >= 3, log.Lines[1].Text);
    }

    [Fact]
    public async Task A_stop_during_the_pause_ends_the_opening()
    {
        var capability = await server.CreateCapabilityAsync();
        await LimitToOneConnectionAsync(capability);
        var log = new ListLogger();
        await using var occupier = await capability.OpenAsRuntimeAsync();
        using var stop = CancellationTokenSource.CreateLinkedTokenSource(Token);
        var opening = Opener(capability.RuntimeConnectionString, log).OpenAsync(stop.Token);
        await WaitUntilAsync(() => log.Lines.Count > 0);

        await stop.CancelAsync();

        await Assert.ThrowsAnyAsync<OperationCanceledException>(
            () => opening.WaitAsync(TimeSpan.FromSeconds(10), Token));
    }

    private static LeaseConnectionOpener Opener(string runtimeConnectionString, ListLogger log) =>
        new(runtimeConnectionString, _identity, log, TimeProvider.System);

    private static async Task LimitToOneConnectionAsync(TestCapability capability)
    {
        await using var admin = await capability.OpenAsAdminAsync();
        await Sql.ExecuteAsync(admin, $"ALTER ROLE {capability.RuntimeRole} CONNECTION LIMIT 1");
    }

    private static async Task WaitUntilAsync(Func<bool> done)
    {
        var deadline = DateTime.UtcNow.AddSeconds(10);
        while (!done())
        {
            Assert.True(DateTime.UtcNow < deadline, "the awaited condition did not come within 10 s");
            await Task.Delay(TimeSpan.FromMilliseconds(20), Token);
        }
    }
}
