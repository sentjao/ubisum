namespace Ubisum.Kernel.Lease;

/// <summary>PostgreSQL's quoting for SQL text that cannot take parameters (DDL, grants).</summary>
internal static class PgQuote
{
    /// <summary>A quoted identifier: <c>id-lease</c> → <c>"id-lease"</c>, an inner double quote doubled.</summary>
    public static string Identifier(string name)
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        return "\"" + name.Replace("\"", "\"\"", StringComparison.Ordinal) + "\"";
    }
}
