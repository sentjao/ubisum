using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The host's capabilities' leases (Kernel spec 4.11, the lease; 11.1 item 1; the author, 19.12): one Kernel service
/// per host, registered by the first <c>AddCapability</c>. It rides on the Generic Host's documented order — every
/// <see cref="IHostedLifecycleService.StartingAsync"/> before any service's <c>StartAsync</c>, every
/// <see cref="IHostedLifecycleService.StoppedAsync"/> after every service's <c>StopAsync</c> — so the start step
/// precedes Orleans and Wolverine, and the release follows their drain, whatever the order of <c>Program.cs</c>'s lines.
/// <list type="bullet">
/// <item><see cref="StartingAsync"/>: the start step — the revision's name once, then each capability one at a time:
/// the lease's connection opened, the generation registered, the capability's database migrated on its DDL connection
/// (<see cref="StartMigration"/>, 11.1, plan row 1.12b). A failure fails the host's start, before <c>/ready</c>, and
/// leaves nothing open.</item>
/// <item><see cref="StartAsync"/>: the leases in the background, one task per capability, concurrently (each its own
/// database and its own handover). Admitted after its own post-lease steps (step 0, <see cref="StepZero"/>, plan row
/// 1.12c), a task opens its capability's gate (<see cref="CapabilityAdmission"/>, plan row 1.13) and holds its lease
/// until the stop; stale, it ends and the replica waits to be stopped.</item>
/// <item><see cref="StoppingAsync"/>: every gate closed, then the tasks cancelled — a candidate stops trying; an
/// admitted lease is kept.</item>
/// <item><see cref="StoppedAsync"/>: each admitted lease released (the heartbeat, then the shared lock), then the
/// lease's connections.</item>
/// </list>
/// A task that ends otherwise stops the host with its own exit code (<see cref="LeaseEnd"/>).
/// </summary>
/// <param name="capabilities">
/// The capabilities the host carries, in the order they were added, each with its own post-lease steps and its gate.
/// </param>
/// <param name="process">The process: its generation and identity.</param>
/// <param name="credentials">
/// The capabilities' Entra credentials: the lease's one token per capability at start; the DDL identity's at each
/// opening of its connection.
/// </param>
/// <param name="lifetime">The host's stop, asked when a lease's task ends.</param>
/// <param name="log">The host's own lines, each naming its capability.</param>
/// <param name="leaseLog">The lease's own lines.</param>
/// <param name="time">The lease's pauses and heartbeat (Kernel spec 3.1).</param>
internal sealed class CapabilityLeases(
    IEnumerable<HostedCapability> capabilities,
    HostProcess process,
    IDatabaseCredentials credentials,
    IHostApplicationLifetime lifetime,
    ILogger<CapabilityLeases> log,
    ILogger<CapabilityLease> leaseLog,
    TimeProvider time) : IHostedLifecycleService, IAsyncDisposable
{
    private readonly LeaseConnectionStrings _connectionStrings = new(credentials);
    private readonly StartMigration _migration = new(process, credentials, log, time);
    private readonly List<HostedLease> _leases = [];
    private readonly List<Task> _runs = [];

    // Not disposed: it has no timer, and a late stop may still cancel it.
    private readonly CancellationTokenSource _stop = new();
    private bool _released;

    /// <summary>The start step: before any service's <c>StartAsync</c>.</summary>
    public async Task StartingAsync(CancellationToken cancellationToken)
    {
        try
        {
            ThrowIfForeignRevision();
            foreach (var capability in capabilities)
            {
                _leases.Add(await StartLeaseAsync(capability, cancellationToken));
            }
        }
        catch
        {
            await ReleaseAsync();
            throw;
        }
    }

    /// <summary>The leases in the background, one task per capability.</summary>
    public Task StartAsync(CancellationToken cancellationToken)
    {
        foreach (var lease in _leases)
        {
            _runs.Add(Task.Run(() => RunAsync(lease), CancellationToken.None));
        }

        return Task.CompletedTask;
    }

    public Task StartedAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    /// <summary>Before any service's <c>StopAsync</c>: the gates closed, the tasks cancelled; the admitted leases kept.</summary>
    public Task StoppingAsync(CancellationToken cancellationToken) => StopRunsAsync();

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    /// <summary>After every service's <c>StopAsync</c>: the leases released, then their connections.</summary>
    public Task StoppedAsync(CancellationToken cancellationToken) => ReleaseAsync().AsTask();

    /// <summary>A host disposed without its stop (another service's start failed): the same release.</summary>
    public ValueTask DisposeAsync() => ReleaseAsync();

    // Once per process, before any capability: a revision made outside our Bicep registers nothing anywhere.
    private void ThrowIfForeignRevision()
    {
        if (Registration.FindForeignRevision(process.Generation) is { } refusal)
        {
            log.ForeignRevisionCritical(refusal);
            throw new StartRefusedException(refusal);
        }
    }

    private async Task<HostedLease> StartLeaseAsync(HostedCapability capability, CancellationToken cancellationToken)
    {
        try
        {
            var connectionString = await _connectionStrings.ForAsync(capability.Capability.Database, cancellationToken);
            var lease = await HostedLease.OpenAsync(
                capability.Name,
                connectionString,
                process,
                capability.Steps,
                capability.Admission,
                leaseLog,
                time,
                cancellationToken);
            var own = process.Generation;
            log.GenerationRegisteredInfo(capability.Name, own.Stamp, own.Revision, own.AppVersion);
            await MigrateOrReleaseAsync(capability.Capability, lease, cancellationToken);
            return lease;
        }
        catch (Exception failed) when (failed is not OperationCanceledException)
        {
            log.StartStepFailedCritical(capability.Name, failed);
            throw;
        }
    }

    // The lease is not yet among the leases the release disposes: a failed migration disposes it here.
    private async Task MigrateOrReleaseAsync(LeasedCapability capability, HostedLease lease, CancellationToken cancellationToken)
    {
        try
        {
            await _migration.RunAsync(capability, cancellationToken);
        }
        catch
        {
            await lease.DisposeAsync();
            throw;
        }
    }

    // Never throws: how it ends decides the exit.
    private async Task RunAsync(HostedLease lease)
    {
        try
        {
            await lease.RunAsync(_stop.Token);
        }
        catch (Exception ended)
        {
            StopTheHostIfNeeded(lease.Capability, ended);
        }
    }

    // The exit code first, then the ordinary stop: every service's stop runs, the lines are flushed.
    private void StopTheHostIfNeeded(string capability, Exception ended)
    {
        var exitCode = LeaseEnd.ExitCodeOf(ended, _stop.IsCancellationRequested);
        if (exitCode is null)
        {
            return;
        }

        if (exitCode == ExitCodes.LeaseLost)
        {
            log.LeaseLostStopsTheHostInfo(capability, exitCode.Value);
        }
        else
        {
            log.LeaseTaskFailedCritical(capability, exitCode.Value, ended);
        }

        Environment.ExitCode = exitCode.Value;
        lifetime.StopApplication();
    }

    // The gates first: a task admitted at this very moment finds its gate closed and does not open it.
    private async Task StopRunsAsync()
    {
        foreach (var capability in capabilities)
        {
            capability.Admission.Close();
        }

        await _stop.CancelAsync();
        await Task.WhenAll(_runs);
    }

    // Once: after the stop, after a failed start step, or at the host's disposal.
    private async ValueTask ReleaseAsync()
    {
        if (_released)
        {
            return;
        }

        _released = true;
        await StopRunsAsync();
        foreach (var lease in _leases)
        {
            await lease.DisposeAsync();
        }
    }
}
