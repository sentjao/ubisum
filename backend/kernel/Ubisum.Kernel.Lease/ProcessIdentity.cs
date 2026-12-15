using System.Text;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The process's identity, sent as the Application Name of every connection the process opens (Kernel spec 4.11, the
/// reaper, item 4; 5.9 item 5): <c>&lt;capability&gt;:&lt;8 hex chosen at the process's start&gt;:&lt;replica name&gt;</c>.
/// Unique per process, not per replica: a restarted container keeps its replica's name and usually PID 1, and a shared
/// identity would let a ghost borrow a living process's sign of life. The unique part comes first, so that the 63-byte
/// cut can only shorten the replica name's tail. Pure: the composition root draws the start number, a random one at
/// every start.
/// </summary>
public sealed record ProcessIdentity
{
    /// <summary>PostgreSQL keeps an Application Name of at most NAMEDATALEN − 1 bytes and cuts the rest silently.</summary>
    public const int MaxBytes = 63;

    private ProcessIdentity(string value) => Value = value;

    /// <summary>What every connection of the process sends, and what the reaper compares as a whole string.</summary>
    public string Value { get; }

    /// <summary>
    /// The identity of a process that drew <paramref name="startNumber"/> at its start. Cut here to 63 bytes, so that
    /// the string the process compares (the reaper's <c>me</c>) is the very one the server keeps.
    /// </summary>
    public static ProcessIdentity Of(string capability, uint startNumber, string replicaName) =>
        new(CutTo63Bytes($"{capability}:{startNumber:x8}:{replicaName}"));

    public override string ToString() => Value;

    // The server replaces anything but printable ASCII in an Application Name with '?', which would make the two
    // strings differ: an identity is ASCII by construction, and a name that is not is a bug, visible.
    private static string CutTo63Bytes(string identity)
    {
        if (identity.Any(c => c is < ' ' or > '~'))
        {
            throw new ArgumentException($"a process's identity must be printable ASCII: \"{identity}\"", nameof(identity));
        }

        return identity.Length <= MaxBytes ? identity : identity[..MaxBytes];
    }
}
