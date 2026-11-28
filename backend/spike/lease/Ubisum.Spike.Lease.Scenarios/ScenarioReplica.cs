namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// One replica running in the test's process (<see cref="ReplicaRun"/>), and what a scenario does to it: wait for
/// its reports, stop it (an explicit release, Ctrl+C) or kill it (nothing released, its session ends - the
/// window closed).
/// </summary>
public sealed class ScenarioReplica : IAsyncDisposable
{
    private readonly CancellationTokenSource _stop = new();
    private readonly CancellationTokenSource _kill = new();
    private readonly Timeline _timeline;

    internal ScenarioReplica(ReplicaOptions options, Timeline timeline)
    {
        Name = options.Me.Name;
        _timeline = timeline;
        Exit = Task.Run(() => RunAsync(options), CancellationToken.None);
    }

    public string Name { get; }

    /// <summary>How its run ended; completes when it does.</summary>
    public Task<ReplicaExit> Exit { get; }

    /// <summary>Its first report of this kind.</summary>
    public Task<ReplicaEvent> ReportsAsync(ReplicaEventKind kind) =>
        _timeline.WaitForAsync(report => report.Replica == Name && report.Kind == kind, Scene.Patience, $"{Name}: {kind}");

    /// <summary>Its first report of this kind made after <paramref name="after"/>.</summary>
    public Task<ReplicaEvent> ReportsAfterAsync(ReplicaEventKind kind, DateTimeOffset after) =>
        _timeline.WaitForAsync(
            report => report.Replica == Name && report.Kind == kind && report.At > after,
            Scene.Patience,
            $"{Name}: {kind} after {after:HH:mm:ss.fff}");

    /// <summary>Its first line for the reader that begins with <paramref name="start"/> (a barrier, a heartbeat's problem).</summary>
    public Task<ReplicaEvent> NotesAsync(string start) =>
        _timeline.WaitForAsync(
            report => report.Replica == Name && report.Kind == ReplicaEventKind.Note && report.Text.StartsWith(start, StringComparison.Ordinal),
            Scene.Patience,
            $"{Name}: a note beginning \"{start}\"");

    /// <summary>Ctrl+C: it releases what it holds and stops; returns how it ended.</summary>
    public async Task<ReplicaExit> StopAsync()
    {
        await _stop.CancelAsync();
        return await Exit.WaitAsync(Scene.Patience, CancellationToken.None);
    }

    /// <summary>The window closed: nothing released, its session ends with the connection.</summary>
    public async Task<ReplicaExit> KillAsync()
    {
        await _kill.CancelAsync();
        return await Exit.WaitAsync(Scene.Patience, CancellationToken.None);
    }

    /// <summary>Its end, waited for: after the lease lost or a refused start it exits by itself.</summary>
    public Task<ReplicaExit> ExitsAsync() => Exit.WaitAsync(Scene.Patience, CancellationToken.None);

    // An exception the run did not expect - a bug - goes into the timeline too, so that a scenario waiting for a
    // report shows it instead of only timing out.
    private async Task<ReplicaExit> RunAsync(ReplicaOptions options)
    {
        try
        {
            return await ReplicaRun.RunAsync(options, _timeline.Add, _stop.Token, _kill.Token);
        }
        catch (Exception crash)
        {
            _timeline.Add(new ReplicaEvent(DateTimeOffset.Now, Name, ReplicaEventKind.Note, $"CRASHED: {crash}"));
            throw;
        }
    }

    public async ValueTask DisposeAsync()
    {
        if (!Exit.IsCompleted)
        {
            await KillAsync();
        }

        _stop.Dispose();
        _kill.Dispose();
    }
}
