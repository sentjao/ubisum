using Npgsql;
using Ubisum.Spike.Lease;

// Spike 57: one fake replica of a capability (Kernel spec 4.11, 13.10).
// Step 4: the lease's connection (4.11, the lease, item 2) and the registration at start ("The generation", item 4).
//
//   dotnet run --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion>
//   e.g.  dotnet run --project Ubisum.Spike.Lease -- A1 20261127T1500000000000Z core--g1 1.0
//
// The database: the local spike container by default; another one in the environment variable UBI_SPIKE_PG.

if (args.Length != 4)
{
    Console.Error.WriteLine("usage: dotnet run --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion>");
    return 2;
}

var me = new Replica(Name: args[0], Stamp: args[1], Revision: args[2], AppVersion: args[3]);
var connectionString = Environment.GetEnvironmentVariable("UBI_SPIKE_PG")
    ?? "Host=127.0.0.1;Port=55432;Username=postgres;Password=spike;Database=postgres;Pooling=false";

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

Log($"registered: stamp {me.Stamp}, revision {me.Revision}, version {me.AppVersion}");
return 0;

void Log(string message) =>
    Console.WriteLine($"{DateTime.Now:HH:mm:ss.fff} [{me.Name}] {message}");
