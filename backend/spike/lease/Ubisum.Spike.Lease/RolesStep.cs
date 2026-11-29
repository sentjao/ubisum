using System.Reflection;
using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>The roles step found the frozen function changed: its text in code is not the one in the database.</summary>
public sealed class FrozenFunctionChangedException(string message) : Exception(message);

/// <summary>
/// The spike's roles step (Kernel spec 5.7): the Kernel's infrastructure in the capability's database - the
/// generation history (4.11, "The generation", item 3) and the reaper's function (4.11, "The reaper", item 6).
/// In production the deploy workflow runs it in every deployment, under SET ROLE to the DDL role; in the spike
/// it runs as postgres, before any replica. Idempotent: run again, it changes nothing.
/// </summary>
public static class RolesStep
{
    /// <summary>The frozen function's header as the catalog shows it - compared structurally, not as text.</summary>
    public const string ReaperArguments = "silence interval, me text";

    public const string ReaperResult = "TABLE(application_name text, pid integer, outcome text)";

    private const string BodyQuote = "$body$";

    /// <summary>
    /// Creates what is absent; checks what is present. <paramref name="runtimeRole"/> - the role the replicas run
    /// under, granted EXECUTE on the reaper's function; null in the spike's runs, where every replica is postgres.
    /// </summary>
    public static async Task RunAsync(NpgsqlConnection admin, string? runtimeRole, CancellationToken cancellationToken)
    {
        await ExecuteAsync(admin, SqlText("generations.sql"), cancellationToken);
        await EnsureReaperAsync(admin, runtimeRole, cancellationToken);
    }

    /// <summary>The reaper's function's text - the one created and the one compared (CRLF to LF, the only normalisation).</summary>
    public static string ReaperText() => SqlText("terminate_silent_lease_holders.sql");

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

    // Created only if absent - never CREATE OR REPLACE, which would change a frozen version under the old
    // replicas silently; if present, its header and its whole body must be exactly ours.
    private static async Task EnsureReaperAsync(NpgsqlConnection admin, string? runtimeRole, CancellationToken cancellationToken)
    {
        var text = ReaperText();
        var present = await ReadReaperAsync(admin, cancellationToken);
        if (present is null)
        {
            await CreateReaperAsync(admin, text, runtimeRole, cancellationToken);
            return;
        }

        var problem = FindDifference(present, BodyOf(text));
        if (problem is not null)
        {
            throw new FrozenFunctionChangedException(
                $"{Reaper.Function}: {problem} - the frozen function was changed in code; restore its text, or create " +
                $"{Reaper.Function}_v2 beside it (Kernel spec 4.11, the reaper, item 6)");
        }
    }

    private static async Task CreateReaperAsync(
        NpgsqlConnection admin, string text, string? runtimeRole, CancellationToken cancellationToken)
    {
        await ExecuteAsync(admin, text, cancellationToken);

        // PostgreSQL grants EXECUTE on every new function to PUBLIC: without this, another capability's runtime
        // role could call it (5.7).
        await ExecuteAsync(admin, $"REVOKE EXECUTE ON FUNCTION {Reaper.Function}(interval, text) FROM PUBLIC", cancellationToken);
        if (runtimeRole is not null)
        {
            await ExecuteAsync(
                admin,
                $"GRANT EXECUTE ON FUNCTION {Reaper.Function}(interval, text) TO {QuoteIdentifier(runtimeRole)}",
                cancellationToken);
        }
    }

    /// <summary>What the catalog holds for the reaper's function; null when it is absent.</summary>
    public sealed record CatalogFunction(string Arguments, string Result, string Language, bool SecurityDefiner, string Body);

    private static async Task<CatalogFunction?> ReadReaperAsync(NpgsqlConnection admin, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(
            $"""
            SELECT pg_get_function_identity_arguments(p.oid), pg_get_function_result(p.oid), l.lanname, p.prosecdef, p.prosrc
            FROM pg_proc p
            JOIN pg_language l ON l.oid = p.prolang
            WHERE p.oid = to_regprocedure('{Reaper.Function}(interval, text)')
            """,
            admin);
        await using var reader = await command.ExecuteReaderAsync(cancellationToken);
        return await reader.ReadAsync(cancellationToken)
            ? new CatalogFunction(reader.GetString(0), reader.GetString(1), reader.GetString(2), reader.GetBoolean(3), reader.GetString(4))
            : null;
    }

    /// <summary>
    /// The comparison - a pure function: null when the catalog's function is exactly ours; otherwise the first
    /// difference. The body byte by byte: a space inside a literal changes behaviour, so no space is "harmless".
    /// </summary>
    public static string? FindDifference(CatalogFunction present, string expectedBody) =>
        present switch
        {
            { Arguments: not ReaperArguments } => $"its arguments are ({present.Arguments}), not ({ReaperArguments})",
            { Result: not ReaperResult } => $"it returns {present.Result}, not {ReaperResult}",
            { Language: not "plpgsql" } => $"its language is {present.Language}, not plpgsql",
            { SecurityDefiner: true } => "it is SECURITY DEFINER, not SECURITY INVOKER",
            _ when present.Body != expectedBody => "its body differs from the Kernel's text",
            _ => null,
        };

    private static string SqlText(string name)
    {
        using var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)
            ?? throw new InvalidOperationException($"the embedded resource {name} is missing - a build error");
        using var reader = new StreamReader(stream);
        return reader.ReadToEnd().ReplaceLineEndings("\n");
    }

    private static async Task ExecuteAsync(NpgsqlConnection connection, string sql, CancellationToken cancellationToken)
    {
        await using var command = new NpgsqlCommand(sql, connection);
        await command.ExecuteNonQueryAsync(cancellationToken);
    }

    private static string QuoteIdentifier(string name) => "\"" + name.Replace("\"", "\"\"", StringComparison.Ordinal) + "\"";
}
