using Npgsql;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// Post-lease step 0's retry (Kernel spec 4.11: "a few quick retries inside the step"; row 1.12c, point 3; the author,
/// 20.12): a transient failure — Npgsql's own <see cref="NpgsqlException.IsTransient"/>, no list of ours: a socket
/// failure or a time-out, classes 08 and 53, <c>57P01</c>–<c>57P05</c>, <c>40001</c>, <c>40P01</c>, <c>55P03</c> — runs
/// the whole step again, at most three times, after a pause of 1 s ± 25 % (Polly's jitter). Anything else, and a
/// cancellation, ends the step at once. Pure.
/// </summary>
internal static class StepZeroRetry
{
    /// <summary>The retries after the first attempt.</summary>
    public const int MaxRetries = 3;

    /// <summary>The pause before each retry, before Polly's jitter of ± 25 %.</summary>
    public static readonly TimeSpan Pause = TimeSpan.FromSeconds(1);

    /// <summary>
    /// Whether <paramref name="failed"/> is worth another attempt: transient by Npgsql, thrown as is (the opening, the
    /// lock, the delta's read) or inside the failed statement's <see cref="InvalidOperationException"/>.
    /// </summary>
    public static bool ShouldRetry(Exception failed) =>
        failed is not OperationCanceledException && NpgsqlFailureOf(failed) is { IsTransient: true };

    /// <summary>The failure as its retry's line names it: the server's SQLSTATE and text, or the client's exception.</summary>
    public static string Describe(Exception failed) => LeaseOpening.Describe(NpgsqlFailureOf(failed) ?? failed);

    private static NpgsqlException? NpgsqlFailureOf(Exception failed) =>
        failed as NpgsqlException ?? failed.InnerException as NpgsqlException;
}
