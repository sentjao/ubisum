using Microsoft.Extensions.Logging;
using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// Opens the lease's connection at start (Kernel spec 4.11, the lease, item 6): an attempt, then a pause of 1 s plus a
/// jitter, until one succeeds, a failure that is not worth retrying ends the start, or the start is stopped. No limit
/// on the attempts: the platform's start probe bounds them. Each different failure is logged once — a "too many
/// clients" that lasts a minute is one line, not sixty.
/// </summary>
/// <param name="source">One attempt.</param>
/// <param name="log">A refusal at Warning, once per change; the opening after a refusal at Information.</param>
/// <param name="time">The pause between attempts (Kernel spec 3.1).</param>
/// <param name="jitter">The pause's jitter.</param>
public sealed class LeaseConnectionOpener(
    ILeaseConnectionSource source,
    ILogger log,
    TimeProvider time,
    Random jitter)
{
    /// <summary>The lease's connection, open; the caller owns it and disposes it.</summary>
    public async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken)
    {
        string? lastFailure = null;
        for (var attempt = 1; ; attempt++)
        {
            try
            {
                var connection = await source.OpenAsync(cancellationToken);
                if (lastFailure is not null)
                {
                    log.LeaseConnectionOpened(attempt);
                }

                return connection;
            }
            catch (Exception failed) when (LeaseOpening.IsWorthRetrying(failed) &&
                                           !cancellationToken.IsCancellationRequested)
            {
                var failure = LeaseOpening.Describe(failed);
                if (failure != lastFailure)
                {
                    log.LeaseConnectionRefused(attempt, failure);
                    lastFailure = failure;
                }
            }

            await PauseBeforeNextAttemptAsync(cancellationToken);
        }
    }

    // 1 s + a jitter of up to 250 ms, drawn anew each time (the author, 16.12).
    private async Task PauseBeforeNextAttemptAsync(CancellationToken cancellationToken)
    {
        var jitterMilliseconds = jitter.Next(0, LeaseOpening.JitterMillisecondsMax + 1);
        var jitterDelay = TimeSpan.FromMilliseconds(jitterMilliseconds);
        var pause = LeaseOpening.Pause + jitterDelay;
        await Task.Delay(pause, time, cancellationToken);
    }
}
