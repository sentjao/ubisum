using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>
/// One attempt to open the lease's connection - the I/O, behind an interface, so that the retry around it is
/// unit-tested (1.7). A failed attempt throws and leaves nothing open.
/// </summary>
public interface ILeaseConnectionSource
{
    Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken);
}

/// <summary>The lease's connection opened from its connection string (not pooled, direct - <see cref="ReplicaRun"/>).</summary>
public sealed class LeaseConnectionSource(string connectionString) : ILeaseConnectionSource
{
    public async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken)
    {
        var connection = new NpgsqlConnection(connectionString);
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
}

/// <summary>
/// Which failure to open the lease's connection is worth another attempt (Kernel spec 4.11, the lease, item 6: "Opening
/// it at start is retried, never fatal"; 5.9: a "too many clients" in a deployment's overlap) - a pure decision.
/// </summary>
public static class LeaseOpening
{
    /// <summary>The pause between attempts (spike value, flagged).</summary>
    public static readonly TimeSpan Pause = TimeSpan.FromSeconds(1);

    /// <summary>
    /// Npgsql's own classification, <see cref="NpgsqlException.IsTransient"/>: too many clients (53300), the server
    /// starting or shutting down (57P03), a failed or lost connection (class 08, 57P01), a socket error or a time-out -
    /// retried. A wrong password (28P01), a missing role or database (28000, 3D000) - a configuration error no retry
    /// cures: the start fails at once, visibly.
    /// </summary>
    public static bool IsWorthRetrying(Exception failed) => failed is NpgsqlException { IsTransient: true };

    /// <summary>A failure as one line: the server's SQLSTATE and text, or the client's exception.</summary>
    public static string Describe(Exception failed) =>
        failed is PostgresException server ? $"{server.SqlState}: {server.MessageText}" : $"{failed.GetType().Name}: {failed.Message}";
}

/// <summary>
/// Opens the lease's connection at start: an attempt every <see cref="LeaseOpening.Pause"/> until one succeeds, a
/// failure that is not worth retrying ends the start, or the run is stopped. Each different failure is reported once -
/// a "too many clients" that lasts a minute is one line, not sixty.
/// </summary>
public sealed class LeaseConnectionOpener(ILeaseConnectionSource source, Journal journal, TimeProvider time)
{
    public async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken)
    {
        string? lastFailure = null;
        for (var attempt = 1; ; attempt++)
        {
            try
            {
                var connection = await source.OpenAsync(cancellationToken);
                if (attempt > 1)
                {
                    journal.Note($"the lease's connection opened at attempt {attempt}");
                }

                return connection;
            }
            catch (Exception failed) when (LeaseOpening.IsWorthRetrying(failed) && !cancellationToken.IsCancellationRequested)
            {
                var failure = LeaseOpening.Describe(failed);
                if (failure != lastFailure)
                {
                    journal.Report(
                        ReplicaEventKind.LeaseConnectionRefused,
                        $"attempt {attempt}: the lease's connection could not be opened ({failure}) -> " +
                        $"an attempt every {LeaseOpening.Pause.TotalSeconds:0} s, never fatal");
                    lastFailure = failure;
                }
            }

            await Task.Delay(LeaseOpening.Pause, time, cancellationToken);
        }
    }
}
