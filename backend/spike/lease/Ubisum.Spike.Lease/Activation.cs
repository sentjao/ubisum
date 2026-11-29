using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>
/// The leader's activation under the exclusive lock (Kernel spec 4.11, the lease, items 3-4; the handover, steps
/// 4-6): Activating (the older generation Superseded), the post-lease steps, Active, then the winner's switch -
/// the shared lock taken, the exclusive one released - and the gate opens.
/// In the spike the post-lease steps are a pause of a given length, logged every second, under the lease's
/// heartbeat: a lost lease stops them at once (<see cref="LeaseLostException"/>). Two named barriers let a
/// scenario test hold the leader just after Activating and just before Active (13.10).
/// </summary>
public static class Activation
{
    /// <summary>No barrier: the console's replicas and every scenario that does not stop the leader there.</summary>
    public static readonly Func<ActivationBarrier, CancellationToken, Task> NoBarriers = (_, _) => Task.CompletedTask;

    public static async Task RunAsync(
        NpgsqlConnection lease,
        Replica me,
        TimeSpan postLeaseSteps,
        Func<ActivationBarrier, CancellationToken, Task> atBarrier,
        Func<CancellationToken, Task>? beforeEachHeartbeatCheck,
        Journal journal,
        CancellationToken cancellationToken)
    {
        await GenerationHistory.RecordActivatingAsync(lease, me, cancellationToken);
        journal.Report(ReplicaEventKind.RecordedActivating, "recorded Activating (the older current generation, if any, Superseded); the gate stays closed");
        await atBarrier(ActivationBarrier.AfterActivating, cancellationToken);

        await RunPostLeaseStepsUnderHeartbeatAsync(lease, postLeaseSteps, beforeEachHeartbeatCheck, journal, cancellationToken);
        await atBarrier(ActivationBarrier.BeforeActive, cancellationToken);

        // Once the steps are done and past the barrier, the rest is not cancelled: Active and the switch complete together.
        await GenerationHistory.RecordActiveAsync(lease, me, CancellationToken.None);
        journal.Report(ReplicaEventKind.RecordedActive, "recorded Active");

        await SwitchToSharedAsync(lease);
        journal.Note("the winner's switch: took the shared lock, released the exclusive one");
    }

    // The steps run on other connections; meanwhile the lease's connection only checks the exclusive lock (4.11,
    // the lease, item 2). The lease lost -> the steps stop at once and the row stays Activating (item 6).
    private static async Task RunPostLeaseStepsUnderHeartbeatAsync(
        NpgsqlConnection lease,
        TimeSpan duration,
        Func<CancellationToken, Task>? beforeEachHeartbeatCheck,
        Journal journal,
        CancellationToken cancellationToken)
    {
        await using var heartbeat = Heartbeat.Start(lease, LeaseMode.Exclusive, journal, beforeEachHeartbeatCheck);
        using var steps = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, heartbeat.LeaseLost);
        try
        {
            await RunPostLeaseStepsAsync(duration, journal, steps.Token);
        }
        catch (OperationCanceledException)
        {
            heartbeat.ThrowIfLost();
            throw;
        }
    }

    // A stand-in for step 0, the pending builds, the final shape pass and the drops (4.11, the handover, step 5).
    private static async Task RunPostLeaseStepsAsync(TimeSpan duration, Journal journal, CancellationToken cancellationToken)
    {
        var seconds = (int)Math.Ceiling(duration.TotalSeconds);
        for (var second = 1; second <= seconds; second++)
        {
            await Task.Delay(TimeSpan.FromSeconds(1), cancellationToken);
            journal.Note($"post-lease steps: {second}/{seconds} s");
        }
    }

    // Never a moment without a lock: the shared lock first (this session's own exclusive lock does not conflict
    // with it), then the exclusive one released.
    private static async Task SwitchToSharedAsync(NpgsqlConnection lease)
    {
        if (!await AdvisoryLock.TrySharedAsync(lease, CancellationToken.None))
        {
            throw new InvalidOperationException("the shared try failed while this session held the exclusive lock - a bug");
        }

        await AdvisoryLock.ReleaseExclusiveAsync(lease, CancellationToken.None);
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
