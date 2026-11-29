using Ubisum.Spike.Lease;

// Spike 57: one fake replica of a capability in one process (Kernel spec 4.11, 13.10) - a thin shell over
// ReplicaRun, which the scenario tests run too (Ubisum.Spike.Lease.Scenarios).
//
//   dotnet build
//   dotnet run --no-build --project Ubisum.Spike.Lease -- roles-step        (once per database, before any replica)
//   dotnet run --no-build --project Ubisum.Spike.Lease -- <name> <stamp> <revision> <appVersion> [<postLeaseStepsSeconds> [<pauseBeforeSharedTrySeconds>]]
//   e.g.  dotnet run --no-build --project Ubisum.Spike.Lease -- B1 20261127T1600000000000Z core--g2 1.1 10
//         dotnet run --no-build --project Ubisum.Spike.Lease -- A2 20261127T1500000000000Z core--g1 1.0 10 30
//   the unit tests:      dotnet run --no-build --project Ubisum.Spike.Lease.Tests
//   the scenario tests:  dotnet run --no-build --project Ubisum.Spike.Lease.Scenarios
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
// A revision copied by hand (4.11, "The generation", item 2): $env:CONTAINER_APP_REVISION = 'core--copy1' before a
// start - the platform's name differs from <revision> (KERNEL_REVISION), and the start fails having registered nothing.
// The database: the local spike container by default; another server in the environment variable UBI_SPIKE_PG (its
// administrator's connection string). The replicas run as the capability's runtime role id-lease in the database lease.
// The process's identity - lease:<8 hex chosen at start>:<name> - is sent as the session's Application Name, so
// pg_stat_activity shows whose session it is and the reaper finds every session of a silent process (4.11).
// roles-step: the spike's roles step (5.7) - the roles id-lease (runtime) and id-lease-ddl (DDL, the owner), the
// database lease, CONNECT revoked from PUBLIC, the roles' settings, and under SET ROLE "id-lease-ddl" the generation
// history and the reaper's function (created if absent, compared byte by byte if present); run it again after
// pulling a new version of the spike.

// The server, as its administrator: the roles step runs as it; the replicas connect as the capability's runtime role.
var server = Environment.GetEnvironmentVariable("UBI_SPIKE_PG")
    ?? "Host=127.0.0.1;Port=55432;Username=postgres;Password=spike;Database=postgres";
var capability = CapabilityRoles.Lease;

if (args is ["roles-step"])
{
    await new RolesStep(server, capability).RunAsync(CancellationToken.None);
    Console.WriteLine(
        $"the roles step: the database {capability.Database}, the roles {capability.RuntimeRole} and {capability.DdlRole}, " +
        "the generation history and the reaper's function are in place");
    return 0;
}

if (args.Length is < 4 or > 6)
{
    Console.Error.WriteLine(
        "usage: dotnet run --no-build --project Ubisum.Spike.Lease -- roles-step | <name> <stamp> <revision> <appVersion> " +
        "[<postLeaseStepsSeconds> [<pauseBeforeSharedTrySeconds>]]");
    return 2;
}

var options = new ReplicaOptions(
    Me: new Replica(Name: args[0], Stamp: args[1], Revision: args[2], AppVersion: args[3])
    {
        // As on Azure: the platform's name of the revision; a copy made by hand is simulated by setting another one.
        PlatformRevision = Environment.GetEnvironmentVariable("CONTAINER_APP_REVISION") ?? args[2],
    },
    ConnectionString: capability.RuntimeConnectionString(server),
    PostLeaseSteps: TimeSpan.FromSeconds(args.Length >= 5 ? int.Parse(args[4]) : 10),
    PauseBeforeSharedTry: TimeSpan.FromSeconds(args.Length == 6 ? int.Parse(args[5]) : 0),
    AtBarrier: Activation.NoBarriers);

using var stop = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) =>
{
    e.Cancel = true;
    stop.Cancel();
};

var exit = await ReplicaRun.RunAsync(
    options,
    report => Console.WriteLine(Journal.Format(report)),
    stop.Token,
    kill: CancellationToken.None);
return (int)exit;
