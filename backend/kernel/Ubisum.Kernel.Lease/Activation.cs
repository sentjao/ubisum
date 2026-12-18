using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The leader's activation under the exclusive lock (Kernel spec 4.11, the lease, item 3; the handover, steps 4–6):
/// its own generation <c>Activating</c> (the older one <c>Superseded</c>), the post-lease steps under the heartbeat,
/// <c>Active</c>, then the winner's switch — the shared lock taken, the exclusive one released.
/// </summary>
/// <param name="session">The lease's session, watched by the heartbeat during the steps.</param>
/// <param name="history">The generation history's writes: Activating, then Active.</param>
/// <param name="steps">The post-lease steps: the exclusive migration steps.</param>
/// <param name="log">Activating and Active at Information; the heartbeat's lines.</param>
/// <param name="time">The heartbeat's interval (Kernel spec 3.1).</param>
public sealed class Activation(
    ILeaseSession session,
    IGenerationWrites history,
    IExclusiveMigrationSteps steps,
    ILogger log,
    TimeProvider time)
{
    /// <summary>
    /// Activates under <paramref name="exclusive"/>, which the caller owns, and returns the shared lock's handle: the
    /// winner's switch done, the exclusive lock released. Stopped, failed or the lease lost before that, the row stays
    /// <c>Activating</c> and the exclusive lock is the caller's to dispose; the next leader runs the steps again.
    /// </summary>
    /// <exception cref="LeaseLostException">The heartbeat found the lease lost during the steps.</exception>
    public async Task<LeaseLock> RunAsync(
        LeaseLock exclusive,
        GenerationStamp ownStamp,
        CancellationToken cancellationToken)
    {
        await history.RecordActivatingAsync(ownStamp, cancellationToken);
        log.RecordedActivatingInfo(ownStamp);

        await RunMigrationStepsUnderHeartbeatAsync(cancellationToken);

        // Once the steps are done, the rest is not cancelled: Active and the switch complete together.
        await history.RecordActiveAsync(ownStamp, CancellationToken.None);
        var shared = await exclusive.SwitchToSharedAsync(CancellationToken.None);
        log.RecordedActiveInfo(ownStamp);
        return shared;
    }

    // The steps run on other connections; meanwhile the lease's connection only checks the exclusive lock (4.11, the
    // lease, item 2). The lease lost: the steps stop at once. The heartbeat is disposed before the exclusive lock's
    // handle, which the caller declared first.
    private async Task RunMigrationStepsUnderHeartbeatAsync(CancellationToken cancellationToken)
    {
        await using var heartbeat = new Heartbeat(session, LeaseMode.Exclusive, log, time);
        using var stepsToken = CancellationTokenSource.CreateLinkedTokenSource(
            cancellationToken,
            heartbeat.LeaseLost);
        try
        {
            await steps.RunAsync(stepsToken.Token);
        }
        catch (OperationCanceledException cancelled) when (heartbeat.LeaseLost.IsCancellationRequested)
        {
            throw new LeaseLostException("the lease was lost during the post-lease steps", cancelled);
        }
    }
}
