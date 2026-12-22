using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// One capability's lease in this host (Kernel spec 4.11, the lease, items 1–3 and 6; 11.1 item 1): its connection,
/// opened and its generation registered at the start step; its run in the background, a candidate until admitted, then
/// the gate opened and the admitted lease held until the stop; its release. It owns the lease's connection until it is
/// disposed.
/// </summary>
internal sealed class HostedLease : IAsyncDisposable
{
    private readonly NpgsqlConnection _connection;
    private readonly LeaseSession _session;
    private readonly CapabilityLease _lease;
    private readonly CapabilityAdmission _admission;

    // Set by the run once admitted; read only by the disposal, after the run has ended.
    private AdmittedLease? _admitted;

    private HostedLease(
        string capability,
        NpgsqlConnection connection,
        LeaseSession session,
        CapabilityLease lease,
        CapabilityAdmission admission)
    {
        Capability = capability;
        _connection = connection;
        _session = session;
        _lease = lease;
        _admission = admission;
    }

    /// <summary>The capability's name, as its lines name it.</summary>
    public string Capability { get; }

    /// <summary>
    /// The start step for one capability: the lease's connection opened — retried, never fatal (4.11, the lease, item
    /// 6) — and the generation registered on it, refused by <see cref="StartRefusedException"/>. A failure leaves
    /// nothing open. The caller owns what it returns and disposes it.
    /// </summary>
    /// <param name="capability">The capability's name.</param>
    /// <param name="connectionString">The capability's database under its runtime role, signed in.</param>
    /// <param name="process">The process: its generation and its identity.</param>
    /// <param name="steps">The leader's post-lease steps.</param>
    /// <param name="admission">The capability's gate, opened by the run at the admission.</param>
    /// <param name="log">The lease's own lines.</param>
    /// <param name="time">The lease's pauses and heartbeat (Kernel spec 3.1).</param>
    /// <param name="cancellationToken">The host's start.</param>
    public static async Task<HostedLease> OpenAsync(
        string capability,
        string connectionString,
        HostProcess process,
        IExclusiveMigrationSteps steps,
        CapabilityAdmission admission,
        ILogger log,
        TimeProvider time,
        CancellationToken cancellationToken)
    {
        var identity = process.IdentityOn(capability);
        var opener = new LeaseConnectionOpener(connectionString, identity, log, time);
        var connection = await opener.OpenAsync(cancellationToken);
        var session = new LeaseSession(connection, identity, log);
        var history = new GenerationHistory(session);
        var lease = LeaseOf(session, history, process, steps, log, time);
        var hosted = new HostedLease(capability, connection, session, lease, admission);
        try
        {
            await history.RegisterAsync(process.Generation, cancellationToken);
            return hosted;
        }
        catch
        {
            await hosted.DisposeAsync();
            throw;
        }
    }

    /// <summary>
    /// Runs until the host's stop: a candidate until admitted, then the gate opened and the admitted lease held until the
    /// stop — kept for <see cref="DisposeAsync"/>. Stale, it returns at once: it holds nothing, its gate never opens, and
    /// it waits to be stopped.
    /// </summary>
    /// <exception cref="LeaseLostException">The lease is lost; its own line said what was seen.</exception>
    public async Task RunAsync(CancellationToken stopping)
    {
        var outcome = await _lease.RunUntilAdmittedAsync(stopping);
        if (outcome.Kind == AdmissionOutcomeKind.Stale)
        {
            return;
        }

        _admitted = outcome.Lease!;
        _admission.Open(_admitted.LeaseLost);
        await HoldUntilStoppedAsync(_admitted, stopping);
    }

    /// <summary>The release: the admitted lease (the heartbeat, then the shared lock), the session, the connection.</summary>
    public async ValueTask DisposeAsync()
    {
        if (_admitted is not null)
        {
            await _admitted.DisposeAsync();
        }

        await _session.EndAsync();
        await _connection.DisposeAsync();
    }

    private static CapabilityLease LeaseOf(
        LeaseSession session,
        GenerationHistory history,
        HostProcess process,
        IExclusiveMigrationSteps steps,
        ILogger log,
        TimeProvider time)
    {
        var own = process.Generation.Stamp;
        var loop = new CandidateLoop(session, history, own, log, time, Random.Shared);
        var activation = new Activation(session, history, steps, log, time);
        return new CapabilityLease(session, loop, activation, own, log, time);
    }

    // The admitted lease is held until the stop; its loss first ends the task as the lost lease.
    private static async Task HoldUntilStoppedAsync(AdmittedLease admitted, CancellationToken stopping)
    {
        using var stoppedOrLost = CancellationTokenSource.CreateLinkedTokenSource(stopping, admitted.LeaseLost);
        try
        {
            await Task.Delay(Timeout.InfiniteTimeSpan, stoppedOrLost.Token);
        }
        catch (OperationCanceledException stopped) when (admitted.LeaseLost.IsCancellationRequested)
        {
            throw new LeaseLostException("the heartbeat found the admitted lease lost", stopped);
        }
    }
}
