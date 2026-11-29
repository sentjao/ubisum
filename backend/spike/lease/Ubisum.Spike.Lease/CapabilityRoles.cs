using Npgsql;

namespace Ubisum.Spike.Lease;

/// <summary>
/// A capability's database and its two roles (Kernel spec 5.7): the runtime role - DML only, used by the runners,
/// the readers, the jobs and the lease's connection - and the DDL role, the owner of the database and of every object
/// in it. In Azure the roles are the capability's two managed identities (Entra principals); locally and in CI
/// ordinary password roles with the same names and the same grants (5.7, the roles step, item 5).
/// </summary>
public sealed record CapabilityRoles(string Database, string RuntimeRole, string DdlRole)
{
    /// <summary>The spike's capability - the lease's own: the database <c>lease</c>, the roles <c>id-lease</c> and <c>id-lease-ddl</c>.</summary>
    public static readonly CapabilityRoles Lease = new("lease", "id-lease", "id-lease-ddl");

    /// <summary>The password of both roles locally and in CI - never in Azure, where the password is an Entra token.</summary>
    public const string LocalPassword = "spike";

    /// <summary>The runtime role's settings in its database (5.7's table; 5.10) - a role's settings apply at every connection by themselves.</summary>
    public static readonly IReadOnlyList<(string Name, string Value)> RuntimeSettings =
        [("statement_timeout", "30s"), ("transaction_timeout", "30s"), ("idle_in_transaction_session_timeout", "30s")];

    /// <summary>The DDL role's settings in its database (5.7's table; 11.2: <c>lock_timeout</c> 5 s).</summary>
    public static readonly IReadOnlyList<(string Name, string Value)> DdlSettings =
        [("statement_timeout", "10min"), ("transaction_timeout", "0"), ("lock_timeout", "5s")];

    /// <summary>The runtime role's connection to the capability's database on the server of <paramref name="server"/>.</summary>
    public string RuntimeConnectionString(string server) => As(server, RuntimeRole);

    /// <summary>The DDL role's connection to the capability's database on the server of <paramref name="server"/>.</summary>
    public string DdlConnectionString(string server) => As(server, DdlRole);

    /// <summary>The same login as <paramref name="server"/> (the administrator's), to the capability's database.</summary>
    public string AdminConnectionString(string server) =>
        new NpgsqlConnectionStringBuilder(server) { Database = Database }.ConnectionString;

    private string As(string server, string role) =>
        new NpgsqlConnectionStringBuilder(server) { Database = Database, Username = role, Password = LocalPassword }.ConnectionString;
}

/// <summary>PostgreSQL's quoting for SQL text that cannot take parameters (DDL) - pure.</summary>
public static class PgQuote
{
    /// <summary>A quoted identifier: <c>id-lease</c> → <c>"id-lease"</c>, an inner double quote doubled.</summary>
    public static string Identifier(string name) => "\"" + name.Replace("\"", "\"\"", StringComparison.Ordinal) + "\"";

    /// <summary>A quoted string literal: an inner single quote doubled.</summary>
    public static string Literal(string text) => "'" + text.Replace("'", "''", StringComparison.Ordinal) + "'";
}
