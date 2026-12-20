using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The statements of a migration's one transaction, in order — at start, and in post-lease step 0 (Kernel spec 11.1;
/// rows 1.12b, point 5c, and 1.12c, point 1; the author, 20.12): the runtime role's default privileges, the missing
/// schemas, <c>USAGE</c> on every schema of the capability's objects, then the other changes applied — at start those
/// taken at start, at step 0 those again and the ones left for it, the foreign keys to tables created later last, as the
/// sorting gives them. Pure.
/// </summary>
internal static class MigrationScript
{
    /// <param name="runtimeRole">The capability's runtime role.</param>
    /// <param name="schemas">The schemas of the capability's objects.</param>
    /// <param name="applied">The changes this migration applies, in the sorting's order.</param>
    public static IReadOnlyList<MigrationStatement> Of(
        PgRole runtimeRole,
        IEnumerable<string> schemas,
        IReadOnlyList<SchemaChange> applied)
    {
        var schemaCreation = applied.Where(change => change.Object == SchemaChangeSorting.Schemas);
        var others = applied.Where(change => change.Object != SchemaChangeSorting.Schemas);
        return
        [
            .. DefaultPrivileges.For(runtimeRole).Select(sql => new MigrationStatement("the default privileges", sql)),
            .. schemaCreation.Select(Statement),
            .. DefaultPrivileges.UsageOn(schemas, runtimeRole).Select(sql => new MigrationStatement("the schemas' usage", sql)),
            .. others.Select(Statement),
        ];
    }

    private static MigrationStatement Statement(SchemaChange change) =>
        new(change.ToString(), change.Sql ?? throw new ArgumentException($"{change} is applied without its SQL - a bug"));
}

/// <summary>One statement of a migration's transaction, and what it applies, for the failure's message.</summary>
internal sealed record MigrationStatement(string What, string Sql);
