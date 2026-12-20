using Microsoft.Extensions.Logging;
using Polly;
using Polly.Retry;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// Post-lease step 0 of one capability (Kernel spec 4.11, the handover, step 5; 11.1; plan row 1.12c, points 1 and 3;
/// the author, 20.12), once the old writer has stopped: the start's migration again (<see cref="MigrationSession"/>) —
/// the DDL connection, the migration lock, the generation re-read, the same sorting — applying in one transaction every
/// change taken at start again and every change left for step 0: a unique index, a foreign key, a check, a changed
/// function. A transient failure runs the whole step again (<see cref="StepZeroRetry"/>); any other failure ends it,
/// and the activation's caller stops the host with exit 70, the generation left <c>Activating</c>.
/// </summary>
/// <param name="process">The process: its generation, re-read against, and its identity on the DDL connection.</param>
/// <param name="credentials">The DDL identity's Entra credential: its token taken at each opening.</param>
/// <param name="log">The host's lines, each naming its capability.</param>
/// <param name="time">The lock's and the retry's pauses (Kernel spec 3.1).</param>
internal sealed class StepZero(
    HostProcess process,
    IDatabaseCredentials credentials,
    ILogger log,
    TimeProvider time)
{
    /// <summary>Step 0 applied, or failed after its retries; nothing is left open.</summary>
    /// <exception cref="Lease.StartRefusedException">A newer generation is current.</exception>
    /// <exception cref="InvalidOperationException">A statement failed, or a change needs a manual step; nothing is applied.</exception>
    public async Task RunAsync(LeasedCapability capability, CancellationToken cancellationToken) =>
        await RetryOnTransient(capability.Name).ExecuteAsync(
            async attempt => await RunOnceAsync(capability, attempt),
            cancellationToken);

    // A transient failure is logged before the pause (Polly's OnRetry); any other ends the step, thrown.
    private ResiliencePipeline RetryOnTransient(string capability) =>
        new ResiliencePipelineBuilder { TimeProvider = time }
            .AddRetry(new RetryStrategyOptions
            {
                ShouldHandle = new PredicateBuilder().Handle<Exception>(StepZeroRetry.ShouldRetry),
                MaxRetryAttempts = StepZeroRetry.MaxRetries,
                BackoffType = DelayBackoffType.Constant,
                Delay = StepZeroRetry.Pause,
                UseJitter = true,
                OnRetry = retry =>
                {
                    var failed = retry.Outcome.Exception!;
                    log.StepZeroRetryWarning(
                        capability,
                        StepZeroRetry.Describe(failed),
                        retry.AttemptNumber + 1,
                        StepZeroRetry.MaxRetries,
                        retry.RetryDelay.TotalSeconds,
                        failed);
                    return ValueTask.CompletedTask;
                },
            })
            .Build();

    private async Task RunOnceAsync(LeasedCapability capability, CancellationToken cancellationToken)
    {
        await using var session = await MigrationSession.OpenAsync(capability, process, credentials, log, time, cancellationToken);
        var changes = await session.ReadChangesAsync(cancellationToken);
        ThrowIfRefused(capability.Name, changes);

        var applied = changes.Where(change => change.Kind is SchemaChangeKind.AtStart or SchemaChangeKind.AtStepZero).ToList();
        var script = MigrationScript.Of(capability.Database.RuntimeRole, session.Schemas, applied);
        await session.ApplyAsync(script, "step 0", cancellationToken);
        LogTheResult(capability.Name, applied);
    }

    // A column that cannot be added refuses the start; found only now, it was dropped by hand since (flagged).
    private static void ThrowIfRefused(string capability, IReadOnlyList<SchemaChange> changes)
    {
        var refused = changes.Where(change => change.Kind == SchemaChangeKind.RefusesTheStart).ToList();
        if (refused.Count > 0)
        {
            throw new InvalidOperationException(
                $"{capability}: step 0 cannot apply the model without a manual step (Kernel spec 11.1): {string.Join("; ", refused)}");
        }
    }

    private void LogTheResult(string capability, IReadOnlyList<SchemaChange> applied)
    {
        foreach (var change in applied)
        {
            log.ChangeAppliedDebug(capability, change.Object, change.What);
        }

        if (applied.Count > 0)
        {
            log.StepZeroAppliedInfo(capability, applied.Count);
        }
        else
        {
            log.StepZeroNoChangesInfo(capability);
        }
    }
}
