namespace Ubisum.Kernel.Lease;

/// <summary>
/// The reaper (Kernel spec 4.11, "The reaper"): its constants and its frozen text. The function is created by the roles
/// step (<see cref="ReaperFunction"/>); a candidate calls it as the first action in every round. Only the reaper is
/// SQL; the loop stays in C#.
/// </summary>
public static class Reaper
{
    /// <summary>
    /// The threshold of silence: five heartbeats (the author, 29.11: "we consider 5 heartbeats as silence, which is
    /// 10 sec"). A constant of the protocol on the lease's key, frozen like the wire.
    /// </summary>
    public static readonly TimeSpan Silence = TimeSpan.FromSeconds(10);

    /// <summary>The function's name, frozen: a changed body is a new function <c>…_v2</c> (4.11, the reaper, item 6).</summary>
    public const string Function = "kernel.terminate_silent_lease_holders";

    /// <summary>Its signature, as <c>to_regprocedure</c> and <c>GRANT … ON FUNCTION</c> take it.</summary>
    public const string Signature = Function + "(interval, text)";

    /// <summary>
    /// The function's text, embedded at build (LF only, .gitattributes). Frozen: never edited — its hash is pinned by a
    /// unit test; a change is a new function <c>…_v2</c> beside it (the author, 15.12).
    /// </summary>
    public static string Text { get; } = KernelSql.Read("terminate_silent_lease_holders.sql");
}
