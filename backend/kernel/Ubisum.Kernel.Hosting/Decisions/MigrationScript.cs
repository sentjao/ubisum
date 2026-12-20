using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The statements of the start's one transaction, in order (Kernel spec 11.1; row 1.12b, point 5c; the author, 20.12):
/// the runtime role's default privileges, the missing schemas, <c>USAGE</c> on every schema of the capability's
/// objects, then the other changes taken at start — the foreign keys to tables created later last, as the sorting gives
/// them. Pure.
/// </summary>
internal static class MigrationScript
{
    /// <param name="runtimeRole">The capability's runtime role.</param>
    /// <param name="schemas">The schemas of the capability's objects.</param>
    /// <param name="atStart">The changes taken at start, in the sorting's order.</param>
    public static IReadOnlyList<MigrationStatement> Of(
        PgRole runtimeRole,
        IEnumerable<string> schemas,
        IReadOnlyList<SchemaChange> atStart)
    {
        var schemaCreation = atStart.Where(change => change.Object == SchemaChangeSorting.Schemas);
        var others = atStart.Where(change => change.Object != SchemaChangeSorting.Schemas);
        return
        [
            .. DefaultPrivileges.For(runtimeRole).Select(sql => new MigrationStatement("the default privileges", sql)),
            .. schemaCreation.Select(Statement),
            .. DefaultPrivileges.UsageOn(schemas, runtimeRole).Select(sql => new MigrationStatement("the schemas' usage", sql)),
            .. others.Select(Statement),
        ];
    }

    private static MigrationStatement Statement(SchemaChange change) =>
        new(change.ToString(), change.Sql ?? throw new ArgumentException($"{change} is taken at start without its SQL - a bug"));
}

/// <summary>One statement of the start's transaction, and what it applies, for the failure's message.</summary>
internal sealed record MigrationStatement(string What, string Sql);
