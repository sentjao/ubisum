namespace Ubisum.Kernel.Lease;

/// <summary>What the catalog holds for the reaper's function (<c>pg_proc</c>): its header, its language, its body.</summary>
public sealed record CatalogFunction(string Arguments, string Result, string Language, bool SecurityDefiner, string Body);

/// <summary>
/// The reaper (Kernel spec 4.11, "The reaper"): its constants, its frozen text and the pure comparison with what the
/// catalog holds. The function is created by the roles step (<see cref="ReaperFunction"/>); a candidate calls it as
/// the first action in every round. Only the reaper is SQL; the loop stays in C#.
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

    /// <summary>Its header as the catalog shows it: compared structurally, not as text.</summary>
    public const string Arguments = "silence interval, me text";

    public const string Result = "TABLE(application_name text, pid integer, outcome text)";

    private const string BodyQuote = "$body$";

    /// <summary>The function's text, embedded at build (LF only, .gitattributes): the one the roles step creates and compares.</summary>
    public static string Text { get; } = KernelSql.Read("terminate_silent_lease_holders.sql");

    /// <summary>What lies between the text's two <c>$body$</c> quotes: <c>pg_proc.prosrc</c>, exactly.</summary>
    public static string BodyOf(string functionText)
    {
        ArgumentNullException.ThrowIfNull(functionText);
        var start = functionText.IndexOf(BodyQuote, StringComparison.Ordinal) + BodyQuote.Length;
        var end = functionText.IndexOf(BodyQuote, start, StringComparison.Ordinal);
        if (start < BodyQuote.Length || end < 0)
        {
            throw new InvalidOperationException($"no body between two {BodyQuote} quotes: the function's text is broken");
        }

        return functionText[start..end];
    }

    /// <summary>
    /// Null when the catalog's function is exactly ours; otherwise the first difference. The body byte by byte: a
    /// space inside a literal changes behaviour, so no space is "harmless".
    /// </summary>
    public static string? FindDifference(CatalogFunction present, string expectedBody)
    {
        ArgumentNullException.ThrowIfNull(present);
        return present switch
        {
            { Arguments: not Arguments } => $"its arguments are ({present.Arguments}), not ({Arguments})",
            { Result: not Result } => $"it returns {present.Result}, not {Result}",
            { Language: not "plpgsql" } => $"its language is {present.Language}, not plpgsql",
            { SecurityDefiner: true } => "it is SECURITY DEFINER, not SECURITY INVOKER",
            _ when present.Body != expectedBody => "its body differs from the Kernel's text",
            _ => null,
        };
    }
}
