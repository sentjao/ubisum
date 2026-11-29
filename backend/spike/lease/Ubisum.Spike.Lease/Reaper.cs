using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>One session the reaper ended - or found gone, or could not see go within its wait.</summary>
public sealed record ReapedSession(string ApplicationName, int Pid, string Outcome);

/// <summary>
/// The reaper (Kernel spec 4.11, "The reaper"): a candidate's first action in every round - the SQL function
/// kernel.terminate_silent_lease_holders ends every session of each process that holds the lease's key and has
/// been silent for longer than <see cref="Silence"/>. Only the reaper is SQL; the loop stays in C#.
/// </summary>
public static class Reaper
{
    /// <summary>
    /// The threshold of silence: five heartbeats (the author, 29.11: "we consider 5 heartbeats as silence, which
    /// is 10 sec"). A constant of the protocol on the lease's key, frozen like the wire - pinned by a unit test.
    /// </summary>
    public static readonly TimeSpan Silence = TimeSpan.FromSeconds(10);

    /// <summary>The function's name - frozen; a changed body is a new function <c>..._v2</c> (4.11, the reaper, item 6).</summary>
    public const string Function = "kernel.terminate_silent_lease_holders";

    /// <summary>
    /// Calls the function on the lease's connection. A row per ended session; none in a calm system. A failure is
    /// the lease's connection lost, like any failed call on it (4.11, the lease, item 6).
    /// </summary>
    public static async Task<IReadOnlyList<ReapedSession>> TerminateSilentHoldersAsync(
        NpgsqlConnection lease, ProcessIdentity me, TimeSpan silence, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            $"SELECT application_name, pid, outcome FROM {Function}(@silence, @me)", lease);
        command.Parameters.AddWithValue("silence", silence);
        command.Parameters.AddWithValue("me", me.Value);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        var reaped = new List<ReapedSession>();
        while (await reader.ReadAsync(cancellationToken))
        {
            reaped.Add(new ReapedSession(reader.GetString(0), reader.GetInt32(1), reader.GetString(2)));
        }

        return reaped;
    }
}
