using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// One attempt to open the lease's connection — the I/O, behind an interface, so that the retry around it
/// (<see cref="LeaseConnectionOpener"/>) is unit-tested. A failed attempt throws and leaves nothing open.
/// </summary>
public interface ILeaseConnectionSource
{
    /// <summary>The lease's connection, open; the caller owns it and disposes it.</summary>
    Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken);
}

/// <summary>
/// The lease's connection as Kernel spec 4.11 (the lease, item 2) has it, whatever the configured string says: not
/// pooled, the process's identity as its <c>Application Name</c>, a connect time-out of 2 s, never enlisted in an
/// ambient transaction. Direct (never through PgBouncer) and under the runtime role — the configuration's part.
/// </summary>
/// <param name="runtimeConnectionString">The capability's database, under its runtime role, direct.</param>
/// <param name="identity">The process's identity, which the reaper compares.</param>
public sealed class LeaseConnectionSource(
    string runtimeConnectionString,
    ProcessIdentity identity) : ILeaseConnectionSource
{
    /// <summary>
    /// Npgsql gives up on a server that stops answering only after the command's time-out plus twice this (spike 57:
    /// 32 s by default, 6 s with 2 s), so a silent server is noticed within about 8 s.
    /// </summary>
    public static readonly TimeSpan ConnectTimeout = TimeSpan.FromSeconds(2);

    /// <summary>The configured string with the lease's own settings over it.</summary>
    public string ConnectionString { get; } =
        new NpgsqlConnectionStringBuilder(runtimeConnectionString)
        {
            Pooling = false,
            ApplicationName = identity.Value,
            Timeout = (int)ConnectTimeout.TotalSeconds,
            Enlist = false,
        }.ConnectionString;

    public async Task<NpgsqlConnection> OpenAsync(CancellationToken cancellationToken)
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
}
