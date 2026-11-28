using Npgsql;
using Ubisum.Spike.Lease;

// Spike 57: one fake replica of a capability (Kernel spec 4.11, 13.10).
// The lease's connection, the registration at start, the candidate loop with the action table, and the leader's
// activation - Activating (the older generation Superseded), the post-lease steps (a pause here), Active, the
// winner's switch to the shared lock, the gate.
//
//   dotnet build Ubisum.Spike.Lease
//   dotnet run --no-build --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion> [<postLeaseStepsSeconds> [<pauseBeforeSharedTrySeconds>]]
//   e.g.  dotnet run --no-build --project Ubisum.Spike.Lease -- B1 20261127T1600000000000Z core--g2 1.1 10
//         dotnet run --no-build --project Ubisum.Spike.Lease -- A2 20261127T1500000000000Z core--g1 1.0 10 30
//
// <postLeaseStepsSeconds>: the length of the simulated post-lease steps, 10 by default.
// <pauseBeforeSharedTrySeconds>: the spike's barrier - once, a pause just before the first shared try, 0 by default
// (13.10: an old replica frozen across a takeover).
//
// Ctrl+C: an explicit release of what it holds, then exit. Closing the window kills it instead (the session ends
// and the server frees the lock) - the way to kill a leader in the middle of its activation.
// The database: the local spike container by default; another one in the environment variable UBI_SPIKE_PG.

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
var connectionString = Environment.GetEnvironmentVariable("UBI_SPIKE_PG")
    ?? "Host=127.0.0.1;Port=55432;Username=postgres;Password=spike;Database=postgres;Pooling=false";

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

Log(outcome == Outcome.Admitted
    ? "the gate OPENS: processing (holds the shared lock). Ctrl+C to stop"
    : "STALE: holds nothing, processes nothing. Ctrl+C to stop");

await WaitForStopAsync();
await ReleaseAtStopAsync(outcome);
return 0;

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

async Task WaitForStopAsync()
{
    try
    {
        await Task.Delay(Timeout.Infinite, stop.Token);
    }
    catch (OperationCanceledException)
    {
        // Ctrl+C: the stop.
    }
}

// The stop: an explicit release (in the Kernel only after a proven drain, 10.4), then exit.
async Task ReleaseAtStopAsync(Outcome held)
{
    if (held == Outcome.Admitted)
    {
        await AdvisoryLock.ReleaseSharedAsync(lease, CancellationToken.None);
        Log("the gate closes; released the shared lock; exit");
    }
    else
    {
        Log("exit");
    }
}

void Log(string message) =>
    Console.WriteLine($"{DateTime.Now:HH:mm:ss.fff} [{me.Name}] {message}");
