namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The process's exit codes when a capability's lease ends it (Kernel spec 4.11, the lease, item 6; the author, 19.12):
/// a convention, seen in the platform's logs. Both are BSD's <c>sysexits.h</c>, clear of 1 and of 126–165 (134 a .NET
/// crash, 137 a kill, 143 the platform's ordinary stop). Set as <see cref="Environment.ExitCode"/> before the host's
/// ordinary stop: the Generic Host never touches it.
/// </summary>
public static class ExitCodes
{
    /// <summary>
    /// <c>EX_TEMPFAIL</c>, "a temporary failure, retry": the lease is lost — the database or the lease's connection;
    /// the restart repairs it.
    /// </summary>
    public const int LeaseLost = 75;

    /// <summary>
    /// <c>EX_SOFTWARE</c>, "an internal software error": any other end of a lease's task — a failed post-lease step, a
    /// bug; look at the <c>Critical</c> line.
    /// </summary>
    public const int Failed = 70;
}
