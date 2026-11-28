using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>
/// The leader's activation under the exclusive lock (Kernel spec 4.11, the lease, items 3-4; the handover, steps
/// 4-6): Activating (the older generation Superseded), the post-lease steps, Active, then the winner's switch -
/// the shared lock taken, the exclusive one released - and the gate opens.
/// In the spike the post-lease steps are a pause of a given length, logged every second, under the lease's
/// heartbeat: a lost lease stops them at once (<see cref="LeaseLostException"/>).
/// </summary>
public static class Activation
{
    public static async Task RunAsync(
        NpgsqlConnection lease, Replica me, TimeSpan postLeaseSteps, Action<string> log, CancellationToken cancellationToken)
    {
        await GenerationHistory.RecordActivatingAsync(lease, me, cancellationToken);
        log($"recorded Activating (the older current generation, if any, Superseded); the gate stays closed");

        await RunPostLeaseStepsUnderHeartbeatAsync(lease, postLeaseSteps, log, cancellationToken);

        // Once the steps are done the rest is not cancelled: Active and the switch complete together.
        await GenerationHistory.RecordActiveAsync(lease, me, CancellationToken.None);
        log("recorded Active");

        await SwitchToSharedAsync(lease);
        log("the winner's switch: took the shared lock, released the exclusive one");
    }

    // The steps run on other connections; meanwhile the lease's connection only checks the exclusive lock (4.11,
    // the lease, item 2). The lease lost -> the steps stop at once and the row stays Activating (item 6).
    private static async Task RunPostLeaseStepsUnderHeartbeatAsync(
        NpgsqlConnection lease, TimeSpan duration, Action<string> log, CancellationToken cancellationToken)
    {
        await using var heartbeat = Heartbeat.Start(lease, LeaseMode.Exclusive, log);
        using var steps = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, heartbeat.LeaseLost);
        try
        {
            await RunPostLeaseStepsAsync(duration, log, steps.Token);
        }
        catch (OperationCanceledException)
        {
            heartbeat.ThrowIfLost();
            throw;
        }
    }

    // A stand-in for step 0, the pending builds, the final shape pass and the drops (4.11, the handover, step 5).
    private static async Task RunPostLeaseStepsAsync(TimeSpan duration, Action<string> log, CancellationToken cancellationToken)
    {
        var seconds = (int)Math.Ceiling(duration.TotalSeconds);
        for (var second = 1; second <= seconds; second++)
        {
            await Task.Delay(TimeSpan.FromSeconds(1), cancellationToken);
            log($"post-lease steps: {second}/{seconds} s");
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
