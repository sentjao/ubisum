using Microsoft.Extensions.Logging;
using Npgsql;
using Polly;
using Polly.Retry;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// Opens the lease's connection at start (Kernel spec 4.11, the lease, items 2 and 6), with the lease's own settings:
/// an attempt, then a pause of 1 s ± 25 % (Polly's retry and its jitter; the author, 17.12), until one succeeds, a
/// failure no retry cures ends the start, or the start is stopped. No limit on the attempts: the platform's start probe
/// bounds them. Each different failure is logged once, with its exception — a "too many clients" that lasts a minute
/// is one line, not sixty.
/// </summary>
/// <param name="runtimeConnectionString">The capability's database, under its runtime role, direct.</param>
/// <param name="identity">The process's identity, which the reaper compares.</param>
/// <param name="log">A refusal at Warning, once per change; the opening after a refusal at Information.</param>
/// <param name="time">The pause between attempts (Kernel spec 3.1).</param>
public sealed class LeaseConnectionOpener(
    string runtimeConnectionString,
    ProcessIdentity identity,
    ILogger log,
    TimeProvider time)
{
    /// <summary>The configured string with the lease's own settings over it.</summary>
    public string ConnectionString { get; } = LeaseOpening.ConnectionStringOf(runtimeConnectionString, identity);

    /// <summary>The lease's connection, open; the caller owns it and disposes it.</summary>
    public async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken)
    {
        var attempts = new Attempts(log);
        var connection = await RetryUntilOpened(attempts).ExecuteAsync(
            async token =>
            {
                attempts.Begin();
                return await OpenOnceAsync(token);
            },
            cancellationToken);
        attempts.Opened();
        return connection;
    }

    // A failure worth retrying is logged before the pause (Polly's OnRetry); any other ends the opening, thrown.
    private ResiliencePipeline RetryUntilOpened(Attempts attempts) =>
        new ResiliencePipelineBuilder { TimeProvider = time }
            .AddRetry(new RetryStrategyOptions
            {
                ShouldHandle = new PredicateBuilder().Handle<Exception>(LeaseOpening.ShouldRetry),
                MaxRetryAttempts = int.MaxValue,
                BackoffType = DelayBackoffType.Constant,
                Delay = LeaseOpening.Pause,
                UseJitter = true,
                OnRetry = retry =>
                {
                    attempts.Refused(retry.Outcome.Exception!);
                    return ValueTask.CompletedTask;
                },
            })
            .Build();

    // A failed attempt leaves nothing open.
    private async ValueTask<NpgsqlConnection> OpenOnceAsync(CancellationToken cancellationToken)
    {
        var connection = new NpgsqlConnection(ConnectionString);
        try
        {
            await connection.OpenAsync(cancellationToken);
            return connection;
        }
        catch
        {
            await connection.DisposeAsync();
            throw;
        }
    }

    // One opening's attempts: how many, and the last failure logged.
    private sealed class Attempts(ILogger log)
    {
        private int _count;
        private string? _lastFailure;

        public void Begin() => _count++;

        public void Refused(Exception failed)
        {
            var failure = LeaseOpening.Describe(failed);
            if (failure == _lastFailure)
            {
                return;
            }

            log.LeaseConnectionRefusedWarn(_count, failed);
            _lastFailure = failure;
        }

        public void Opened()
        {
            if (_lastFailure is not null)
            {
                log.LeaseConnectionOpenedInfo(_count);
            }
        }
    }
}
