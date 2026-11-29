namespace Ubisum.Spike.Lease;

/// <summary>
/// The leader's activation under the exclusive lock (Kernel spec 4.11, the lease, items 3-4; the handover, steps
/// 4-6): Activating (the older generation Superseded), the post-lease steps, Active, then the winner's switch -
/// the shared lock taken, the exclusive one released - and the gate opens.
/// In the spike the post-lease steps are a pause of a given length, logged every second, under the lease's
/// heartbeat: a lost lease stops them at once (<see cref="LeaseLostException"/>). Two named barriers let a
/// scenario test hold the leader just after Activating and just before Active (13.10).
/// </summary>
/// <param name="session">The lease's session, watched by the heartbeat during the steps.</param>
/// <param name="history">The generation history: Activating, then Active.</param>
/// <param name="journal">The activation's reports.</param>
/// <param name="time">The steps' pause and the heartbeat's interval (Kernel spec 3.1).</param>
public sealed class Activation(ILeaseSession session, IGenerationHistory history, Journal journal, TimeProvider time)
{
    /// <summary>No barrier: the console's replicas and every scenario that does not stop the leader there.</summary>
    public static readonly Func<ActivationBarrier, CancellationToken, Task> NoBarriers = (_, _) => Task.CompletedTask;

    /// <summary>
    /// Activates under <paramref name="exclusive"/>, which the caller owns; returns the shared lock's handle - the
    /// winner's switch done, the exclusive one released. Stopped or failed before that, the exclusive lock is the
    /// caller's to dispose and the row stays Activating.
    /// </summary>
    public async Task<LeaseLock> RunAsync(
        LeaseLock exclusive,
        Replica me,
        TimeSpan postLeaseSteps,
        Func<ActivationBarrier, CancellationToken, Task> atBarrier,
        Func<CancellationToken, Task>? beforeEachHeartbeatCheck,
        CancellationToken cancellationToken)
    {
        await history.RecordActivatingAsync(me, cancellationToken);
        journal.Report(ReplicaEventKind.RecordedActivating, "recorded Activating (the older current generation, if any, Superseded); the gate stays closed");
        await atBarrier(ActivationBarrier.AfterActivating, cancellationToken);

        await RunPostLeaseStepsUnderHeartbeatAsync(postLeaseSteps, beforeEachHeartbeatCheck, cancellationToken);
        await atBarrier(ActivationBarrier.BeforeActive, cancellationToken);

        // Once the steps are done and past the barrier, the rest is not cancelled: Active and the switch complete together.
        await history.RecordActiveAsync(me, CancellationToken.None);
        journal.Report(ReplicaEventKind.RecordedActive, "recorded Active");

        var shared = await exclusive.SwitchToSharedAsync(CancellationToken.None);
        journal.Note("the winner's switch: took the shared lock, released the exclusive one");
        return shared;
    }

    // The steps run on other connections; meanwhile the lease's connection only checks the exclusive lock (4.11,
    // the lease, item 2). The lease lost -> the steps stop at once and the row stays Activating (item 6). The
    // heartbeat is disposed before the exclusive lock's handle (3c-1): the caller declared that one first.
    private async Task RunPostLeaseStepsUnderHeartbeatAsync(
        TimeSpan duration, Func<CancellationToken, Task>? beforeEachHeartbeatCheck, CancellationToken cancellationToken)
    {
        await using var heartbeat = new Heartbeat(session, LeaseMode.Exclusive, journal, time, beforeEachHeartbeatCheck);
        using var steps = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, heartbeat.LeaseLost);
        try
        {
            await RunPostLeaseStepsAsync(duration, steps.Token);
        }
        catch (OperationCanceledException)
        {
            heartbeat.ThrowIfLost();
            throw;
        }
    }

    // A stand-in for step 0, the pending builds, the final shape pass and the drops (4.11, the handover, step 5).
    private async Task RunPostLeaseStepsAsync(TimeSpan duration, CancellationToken cancellationToken)
    {
        var seconds = (int)Math.Ceiling(duration.TotalSeconds);
        for (var second = 1; second <= seconds; second++)
        {
            await Task.Delay(TimeSpan.FromSeconds(1), time, cancellationToken);
            journal.Note($"post-lease steps: {second}/{seconds} s");
        }
    }
}

/// <summary>Where a scenario test may hold the leader (13.10's named barriers): in production code, no barrier.</summary>
public enum ActivationBarrier
{
    /// <summary>Activating committed; the post-lease steps not begun.</summary>
    AfterActivating,

    /// <summary>Every post-lease step done; Active not yet recorded.</summary>
    BeforeActive,
}
