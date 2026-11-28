using Npgsql;
using Ubisum.Spike.Lease;

// Spike 57: one fake replica of a capability (Kernel spec 4.11, 13.10).
// The lease's connection, the registration at start, the candidate loop with the action table, the leader's
// activation - Activating (the older generation Superseded), the post-lease steps (a pause here), Active, the
// winner's switch to the shared lock, the gate - and the lease's heartbeat while it holds a lock.
//
//   dotnet build
//   dotnet run --no-build --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion> [<postLeaseStepsSeconds> [<pauseBeforeSharedTrySeconds>]]
//   e.g.  dotnet run --no-build --project Ubisum.Spike.Lease -- B1 20261127T1600000000000Z core--g2 1.1 10
//         dotnet run --no-build --project Ubisum.Spike.Lease -- A2 20261127T1500000000000Z core--g1 1.0 10 30
//   the tests:  dotnet run --no-build --project Ubisum.Spike.Lease.Tests
//
// <postLeaseStepsSeconds>: the length of the simulated post-lease steps, 10 by default.
// <pauseBeforeSharedTrySeconds>: the spike's barrier - once, a pause just before the first shared try, 0 by default
// (13.10: an old replica frozen across a takeover).
//
// Ctrl+C: an explicit release of what it holds, then exit. Closing the window kills it instead (the session ends
// and the server frees the lock) - the way to kill a leader in the middle of its activation.
// The lease lost - the heartbeat's check, or any call on the lease's connection, failed: the processing stops at
// once and the process exits with 3, releasing nothing (4.11, the lease, item 6).
// Exit codes: 0 stopped, 1 start refused, 2 usage, 3 the lease lost.
// The database: the local spike container by default; another one in the environment variable UBI_SPIKE_PG.
// The replica's name is sent as the session's Application Name, so pg_stat_activity shows whose session it is.

if (args.Length is < 4 or > 6)
{
    Console.Error.WriteLine(
        "usage: dotnet run --no-build --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion> " +
        "[<postLeaseStepsSeconds> [<pauseBeforeSharedTrySeconds>]]");
    return 2;
}

var me = new Replica(Name: args[0], Stamp: args[1], Revision: args[2], AppVersion: args[3]);
var postLeaseSteps = TimeSpan.FromSeconds(args.Length >= 5 ? int.Parse(args[4]) : 10);
var pauseBeforeSharedTry = TimeSpan.FromSeconds(args.Length == 6 ? int.Parse(args[5]) : 0);
var connectionString = new NpgsqlConnectionStringBuilder(
    Environment.GetEnvironmentVariable("UBI_SPIKE_PG")
    ?? "Host=127.0.0.1;Port=55432;Username=postgres;Password=spike;Database=postgres;Pooling=false")
{
    ApplicationName = me.Name,
}.ConnectionString;

using var stop = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) =>
{
    e.Cancel = true;
    stop.Cancel();
};

// The lease's own connection: not pooled, direct, autocommit; every write of the generation's row goes through it.
await using var lease = new NpgsqlConnection(connectionString);
await lease.OpenAsync();
Log($"the lease's connection is open, session PID {lease.ProcessID}");

try
{
    return await RunReplicaAsync();
}
catch (LeaseLostException lost)
{
    Log($"LEASE LOST: {lost.Message} -> stops processing at once and exits with 3 (the platform restarts it)");
    return 3;
}
catch (NpgsqlException failed)
{
    // Outside a heartbeat - in the candidate loop, or writing the generation's row - a failed call on the lease's
    // connection is the same loss.
    Log($"LEASE LOST: the lease's connection failed ({failed.GetType().Name}: {failed.Message}) -> exits with 3");
    return 3;
}

async Task<int> RunReplicaAsync()
{
    if (!await TryRegisterAsync())
    {
        return 1;
    }

    Outcome outcome;
    try
    {
        outcome = await CandidateLoop.RunAsync(lease, me, pauseBeforeSharedTry, Log, stop.Token);
    }
    catch (OperationCanceledException)
    {
        Log("stopped in the loop; exit");
        return 0;
    }

    if (outcome == Outcome.Leader)
    {
        if (!await TryActivateAsync())
        {
            return 0;
        }

        outcome = Outcome.Admitted;
    }

    if (outcome == Outcome.Stale)
    {
        Log("STALE: holds nothing, processes nothing. Ctrl+C to stop");
        await WaitUntilCancelledAsync(stop.Token);
        Log("exit");
        return 0;
    }

    Log($"the gate OPENS: processing (holds the shared lock; the heartbeat every {Heartbeat.Interval.TotalSeconds:0} s). Ctrl+C to stop");
    await ProcessUntilStopAsync();
    await AdvisoryLock.ReleaseSharedAsync(lease, CancellationToken.None);
    Log("the gate closes; released the shared lock; exit");
    return 0;
}

async Task<bool> TryRegisterAsync()
{
    try
    {
        await GenerationHistory.RegisterAsync(lease, me, CancellationToken.None);
    }
    catch (StartRefusedException refused)
    {
        Log($"START REFUSED: {refused.Message}");
        return false;
    }

    Log($"registered: stamp {me.Stamp}, revision {me.Revision}, version {me.AppVersion}; the candidate loop on key {AdvisoryLock.LeaseKey}");
    return true;
}

async Task<bool> TryActivateAsync()
{
    try
    {
        await Activation.RunAsync(lease, me, postLeaseSteps, Log, stop.Token);
        return true;
    }
    catch (OperationCanceledException)
    {
        // Stopped before Active: the row stays Activating; the next replica to get the exclusive lock runs the
        // steps again from the start.
        await AdvisoryLock.ReleaseExclusiveAsync(lease, CancellationToken.None);
        Log("stopped during the activation: the row stays Activating; released the exclusive lock; exit");
        return false;
    }
}

// Admitted: "processing" until Ctrl+C, under the heartbeat; the lease lost ends it at once.
async Task ProcessUntilStopAsync()
{
    await using var heartbeat = Heartbeat.Start(lease, LeaseMode.Shared, Log);
    using var processing = CancellationTokenSource.CreateLinkedTokenSource(stop.Token, heartbeat.LeaseLost);
    await WaitUntilCancelledAsync(processing.Token);
    heartbeat.ThrowIfLost();
}

static async Task WaitUntilCancelledAsync(CancellationToken cancellationToken)
{
    try
    {
        await Task.Delay(Timeout.Infinite, cancellationToken);
    }
    catch (OperationCanceledException)
    {
        // Cancelled: the stop, or the lease lost.
    }
}

void Log(string message) =>
    Console.WriteLine($"{DateTime.Now:HH:mm:ss.fff} [{me.Name}] {message}");
