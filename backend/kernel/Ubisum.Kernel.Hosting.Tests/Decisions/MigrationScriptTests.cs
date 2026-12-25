using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The start's one transaction (Kernel spec 11.1; row 1.12b, point 5c; the author, 20.12): the default privileges, the
/// missing schemas, the schemas' usage, then the changes.
/// </summary>
public sealed class MigrationScriptTests
{
    private static readonly PgRole _runtime = PgRole.Create("incident", RoleType.RuntimeRole);

    [Fact]
    public void The_default_privileges_are_four_statements_without_IN_SCHEMA() =>
        Assert.Equal(
            [
                "ALTER DEFAULT PRIVILEGES GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO id_incident",
                "ALTER DEFAULT PRIVILEGES GRANT USAGE, SELECT ON SEQUENCES TO id_incident",
                "ALTER DEFAULT PRIVILEGES GRANT EXECUTE ON FUNCTIONS TO id_incident",
                "ALTER DEFAULT PRIVILEGES GRANT USAGE ON SCHEMAS TO id_incident",
            ],
            DefaultPrivileges.For(_runtime));

    [Fact]
    public void Each_schema_gets_usage_once() =>
        Assert.Equal(
            ["GRANT USAGE ON SCHEMA public TO id_incident", "GRANT USAGE ON SCHEMA incident_extra TO id_incident"],
            DefaultPrivileges.UsageOn(["public", "incident_extra", "public"], _runtime));

    [Fact]
    public void The_privileges_go_to_the_runtime_role_only() =>
        Assert.Throws<ArgumentException>(() => DefaultPrivileges.For(PgRole.Create("incident", RoleType.DdlRole)));

    [Fact]
    public void The_schemas_are_created_after_the_default_privileges_and_granted_before_the_other_changes()
    {
        SchemaChange[] atStart =
        [
            new(SchemaChangeKind.AtStart, SchemaChangeSorting.Schemas, "the missing schemas", "CREATE SCHEMA s;"),
            new(SchemaChangeKind.AtStart, "s.widgets", "the new table", "CREATE TABLE s.widgets ();"),
        ];

        var script = MigrationScript.Of(_runtime, ["s"], atStart);

        Assert.Equal(
            [
                "ALTER DEFAULT PRIVILEGES GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO id_incident",
                "ALTER DEFAULT PRIVILEGES GRANT USAGE, SELECT ON SEQUENCES TO id_incident",
                "ALTER DEFAULT PRIVILEGES GRANT EXECUTE ON FUNCTIONS TO id_incident",
                "ALTER DEFAULT PRIVILEGES GRANT USAGE ON SCHEMAS TO id_incident",
                "CREATE SCHEMA s;",
                "GRANT USAGE ON SCHEMA s TO id_incident",
                "CREATE TABLE s.widgets ();",
            ],
            script.Select(statement => statement.Sql));
        Assert.Equal("s.widgets: the new table", script[^1].What);
    }

    [Fact]
    public void With_no_change_the_privileges_and_the_usage_are_set_again() =>
        Assert.Equal(5, MigrationScript.Of(_runtime, ["public"], []).Count);
}
