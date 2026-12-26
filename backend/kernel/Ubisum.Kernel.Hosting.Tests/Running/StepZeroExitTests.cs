using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Testing;
using Weasel.Postgresql.Tables;
using static Ubisum.Kernel.Hosting.Tests.MigrationModel;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// A failed post-lease step 0 (plan row 1.12c, points 1, 3 and 4; the author, 20.12): a statement that no retry cures
/// rolls back the whole step, and the host stops with 70 and a <c>Critical</c> line, its generation left
/// <c>Activating</c> for the next leader. In the exit codes' collection: <see cref="Environment.ExitCode"/> is the
/// process's.
/// </summary>
[Collection(typeof(ExitCodeCollection))]
public sealed class StepZeroExitTests : IDisposable
{
    private readonly PostgreSqlServer _server;

    public StepZeroExitTests(PostgreSqlServer server)
    {
        _server = server;
        Environment.ExitCode = 0;
    }

    public void Dispose() => Environment.ExitCode = 0;

    [Fact]
    public async Task A_unique_index_over_duplicates_rolls_back_step_zero_and_stops_the_host_with_70()
    {
        var database = await _server.CreateCapabilityAsync("step-zero-failing");
        await using (var earlier = TestHost.Of<StepZeroFailing>(_server, Stamps.Own, before: Release<IStepZeroFailingStore>(WidgetCount(1), Widgets())))
        {
            await earlier.StartAsync();
            await earlier.StopAsync();
        }

        await database.ExecuteAsDdlRoleAsync(
            $"INSERT INTO {Schema}.widgets (id, name) VALUES (gen_random_uuid(), 'same'), (gen_random_uuid(), 'same')");
        await using var host = TestHost.Of<StepZeroFailing>(
            _server,
            Stamps.Own,
            before: Release<IStepZeroFailingStore>(
                WidgetCount(2),
                Widgets(table => table.Indexes.Add(new IndexDefinition("ux_widgets_name") { Columns = ["name"], IsUnique = true }))));
        await host.StartAsync();

        await host.WaitForShutdownAsync();

        Assert.Equal(ExitCodes.Failed, Environment.ExitCode);
        var critical = Assert.Single(host.Log.Lines, line => line is { EventId: 4311, Level: LogLevel.Critical });
        var failed = Assert.IsType<InvalidOperationException>(critical.Exception);
        Assert.Equal(
            $"step-zero-failing: step 0 failed at {Schema}.widgets: the new unique index \"ux_widgets_name\"; none of it is applied",
            failed.Message);
        Assert.Equal("23505", Assert.IsType<PostgresException>(failed.InnerException).SqlState);
        Assert.DoesNotContain(host.Log.Lines, line => line.EventId == 4332);
        Assert.Equal(["1"], await database.ColumnAsync($"SELECT {Schema}.widget_count()::text"));   // replaced before the index, rolled back
        Assert.Equal("Activating", await database.StateOfAsync(Stamps.Own));
    }
}
