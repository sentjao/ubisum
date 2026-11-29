using System.Reflection;

namespace Ubisum.Spike.Lease;

/// <summary>One session the reaper ended - or found gone, or could not see go within its wait.</summary>
public sealed record ReapedSession(string ApplicationName, int Pid, string Outcome);

/// <summary>What the catalog holds for the reaper's function (pg_proc): its header, its language, its body.</summary>
public sealed record CatalogFunction(string Arguments, string Result, string Language, bool SecurityDefiner, string Body);

/// <summary>
/// The reaper (Kernel spec 4.11, "The reaper") - its constants, its frozen text and the pure comparison with what the
/// catalog holds (1.7: a static class only pure). The call is <see cref="ILeaseSession.TerminateSilentHoldersAsync"/>,
/// a candidate's first action in every round; the function is created by the roles step (<see cref="RolesStep"/>).
/// Only the reaper is SQL; the loop stays in C#.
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

    /// <summary>The frozen function's header as the catalog shows it - compared structurally, not as text.</summary>
    public const string Arguments = "silence interval, me text";

    public const string Result = "TABLE(application_name text, pid integer, outcome text)";

    private const string BodyQuote = "$body$";

    /// <summary>
    /// The function's text - the one the roles step creates and compares: the assembly's own embedded
    /// <c>sql/terminate_silent_lease_holders.sql</c>, fixed at build (CRLF to LF, the only normalisation).
    /// </summary>
    public static string Text { get; } = EmbeddedSql.Read("terminate_silent_lease_holders.sql");

    /// <summary>The body of a function's text: what lies between its two <c>$body$</c> quotes - pg_proc.prosrc, exactly.</summary>
    public static string BodyOf(string functionText)
    {
        var start = functionText.IndexOf(BodyQuote, StringComparison.Ordinal) + BodyQuote.Length;
        var end = functionText.IndexOf(BodyQuote, start, StringComparison.Ordinal);
        if (start < BodyQuote.Length || end < 0)
        {
            throw new InvalidOperationException($"no body between two {BodyQuote} quotes - the function's text is broken");
        }

        return functionText[start..end];
    }

    /// <summary>
    /// The comparison: null when the catalog's function is exactly ours; otherwise the first difference. The body
    /// byte by byte: a space inside a literal changes behaviour, so no space is "harmless".
    /// </summary>
    public static string? FindDifference(CatalogFunction present, string expectedBody) =>
        present switch
        {
            { Arguments: not Arguments } => $"its arguments are ({present.Arguments}), not ({Arguments})",
            { Result: not Result } => $"it returns {present.Result}, not {Result}",
            { Language: not "plpgsql" } => $"its language is {present.Language}, not plpgsql",
            { SecurityDefiner: true } => "it is SECURITY DEFINER, not SECURITY INVOKER",
            _ when present.Body != expectedBody => "its body differs from the Kernel's text",
            _ => null,
        };
}

/// <summary>The SQL texts embedded in the assembly (the .csproj): fixed at build, the same at every read.</summary>
public static class EmbeddedSql
{
    public static string Read(string name)
    {
        using var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)
            ?? throw new InvalidOperationException($"the embedded resource {name} is missing - a build error");
        using var reader = new StreamReader(stream);
        return reader.ReadToEnd().ReplaceLineEndings("\n");
    }
}
