using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The runtime role's privileges on what the DDL role creates (Kernel spec 11.1, 5.7; row 1.12b, point 5c; the author,
/// 20.12): first in the delta's transaction at every start, idempotent, not counted among its changes. Without
/// <c>IN SCHEMA</c>: per database, any schema the DDL role creates objects in. DML only on tables (least privilege: no
/// <c>TRUNCATE</c>, <c>REFERENCES</c>, <c>TRIGGER</c>); <c>nextval</c> on sequences, no <c>setval</c>. Pure.
/// </summary>
internal static class DefaultPrivileges
{
    /// <summary>The four statements, before any object is created.</summary>
    public static IReadOnlyList<string> For(PgRole runtimeRole)
    {
        var role = RuntimeRole(runtimeRole);
        return
        [
            $"ALTER DEFAULT PRIVILEGES GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO {role}",
            $"ALTER DEFAULT PRIVILEGES GRANT USAGE, SELECT ON SEQUENCES TO {role}",
            $"ALTER DEFAULT PRIVILEGES GRANT EXECUTE ON FUNCTIONS TO {role}",
            $"ALTER DEFAULT PRIVILEGES GRANT USAGE ON SCHEMAS TO {role}",
        ];
    }

    /// <summary>
    /// <c>USAGE</c> on each schema of the capability's objects, after the missing ones are created: the default
    /// privileges cover only the schemas created from now on. Each schema once, in its first order.
    /// </summary>
    /// <param name="schemas">The schemas of the store's objects, written as Weasel writes them in its DDL.</param>
    /// <param name="runtimeRole">The capability's runtime role.</param>
    public static IReadOnlyList<string> UsageOn(IEnumerable<string> schemas, PgRole runtimeRole)
    {
        var role = RuntimeRole(runtimeRole);
        return [.. schemas.Distinct(StringComparer.Ordinal).Select(schema => $"GRANT USAGE ON SCHEMA {schema} TO {role}")];
    }

    private static string RuntimeRole(PgRole role)
    {
        ArgumentNullException.ThrowIfNull(role);
        return role.Type == RoleType.RuntimeRole
            ? role.Name
            : throw new ArgumentException($"{role} is a {role.Type}: the privileges go to the runtime role", nameof(role));
    }
}
