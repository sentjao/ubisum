using Npgsql;
using Ubisum.Spike.Lease;

// Spike 57: one fake replica of a capability (Kernel spec 4.11, 13.10).
// Step 5: the lease's connection, the registration at start, and the candidate loop with the action table.
// The activation itself (Activating, the post-lease steps, Active, the gate) is the next step: a LEADER only
// reports what it would do and holds the exclusive lock.
//
//   dotnet build Ubisum.Spike.Lease
//   dotnet run --no-build --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion>
//   e.g.  dotnet run --no-build --project Ubisum.Spike.Lease -- A1 20261127T1500000000000Z core--g1 1.0
//
// Ctrl+C: an explicit release of what it holds, then exit. Closing the window kills it instead (the session ends
// and the server frees the lock).
// The database: the local spike container by default; another one in the environment variable UBI_SPIKE_PG.

if (args.Length != 4)
{
    Console.Error.WriteLine("usage: dotnet run --no-build --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion>");
    return 2;
}

var me = new Replica(Name: args[0], Stamp: args[1], Revision: args[2], AppVersion: args[3]);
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

try
{
    await GenerationHistory.RegisterAsync(lease, me, CancellationToken.None);
}
catch (StartRefusedException refused)
{
    Log($"START REFUSED: {refused.Message}");
    return 1;
}

Log($"registered: stamp {me.Stamp}, revision {me.Revision}, version {me.AppVersion}; the candidate loop on key {AdvisoryLock.LeaseKey}");

Outcome outcome;
try
{
    outcome = await CandidateLoop.RunAsync(lease, me, Log, stop.Token);
}
catch (OperationCanceledException)
{
    Log("stopped in the loop; exit");
    return 0;
}

Log(outcome switch
{
    Outcome.Admitted => "the gate OPENS: processing (holds the shared lock). Ctrl+C to stop",
    Outcome.Leader => "holds the EXCLUSIVE lock (the activation comes in the next step). Ctrl+C to stop",
    _ => "STALE: holds nothing, processes nothing. Ctrl+C to stop",
});

try
{
    await Task.Delay(Timeout.Infinite, stop.Token);
}
catch (OperationCanceledException)
{
    // Ctrl+C: the stop.
}

// The stop: an explicit release (in the Kernel only after a proven drain, 10.4), then exit.
switch (outcome)
{
    case Outcome.Admitted:
        await AdvisoryLock.ReleaseSharedAsync(lease, CancellationToken.None);
        Log("the gate closes; released the shared lock; exit");
        break;
    case Outcome.Leader:
        await AdvisoryLock.ReleaseExclusiveAsync(lease, CancellationToken.None);
        Log("released the exclusive lock; exit");
        break;
    default:
        Log("exit");
        break;
}

return 0;

void Log(string message) =>
    Console.WriteLine($"{DateTime.Now:HH:mm:ss.fff} [{me.Name}] {message}");
