namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// A deployment's identity as the scenarios use it (Kernel spec 4.11, "The generation"): the stamp, the
/// revision's name and the image tag - the same values as the runs by hand of 27.-28.11.
/// </summary>
public sealed record Generation(string Stamp, string Revision, string AppVersion)
{
    public static readonly Generation Old = new("20261127T1400000000000Z", "core--g0", "0.9");
    public static readonly Generation A = new("20261127T1500000000000Z", "core--g1", "1.0");
    public static readonly Generation B = new("20261127T1600000000000Z", "core--g2", "1.1");
    public static readonly Generation C = new("20261127T1700000000000Z", "core--g3", "1.2");

    /// <summary>A rollback through the same Bicep: A's old image under a new, newer stamp (4.11, "The generation").</summary>
    public static readonly Generation RollbackToA = new("20261127T1800000000000Z", "core--g4", "1.0");

    /// <summary>One replica of this generation; the name labels its reports and its session.</summary>
    public Replica Replica(string name) => new(name, Stamp, Revision, AppVersion);
}
