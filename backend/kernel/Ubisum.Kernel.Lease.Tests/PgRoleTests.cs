namespace Ubisum.Kernel.Lease.Tests;

/// <summary>A capability's roles' names (Kernel spec 5.7; the author, 15.12: PgRole, "_" instead of "-").</summary>
public sealed class PgRoleTests
{
    [Theory]
    [InlineData("incident", RoleType.RuntimeRole, "id_incident")]
    [InlineData("incident", RoleType.DdlRole, "id_incident_ddl")]
    [InlineData("device-telemetry", RoleType.RuntimeRole, "id_device_telemetry")]
    [InlineData("device-telemetry", RoleType.DdlRole, "id_device_telemetry_ddl")]
    [InlineData("host-core", RoleType.RuntimeRole, "id_host_core")]
    public void The_name_is_the_capabilitys_with_underscores(string capability, RoleType type, string name)
    {
        var role = PgRole.Create(capability, type);

        Assert.Equal(name, role.Name);
        Assert.Equal(type, role.Type);
        Assert.Equal(name, role.ToString());
    }

    [Theory]
    [InlineData("")]
    [InlineData("Incident")]                 // upper case would need quotes
    [InlineData("device_telemetry")]         // a capability's name has '-', never '_'
    [InlineData("1incident")]
    [InlineData("-incident")]
    [InlineData("incident;drop role x")]
    [InlineData("incident\"")]
    [InlineData("инцидент")]
    public void Anything_else_is_refused(string capability) =>
        Assert.Throws<ArgumentException>(() => PgRole.Create(capability, RoleType.RuntimeRole));

    [Fact]
    public void The_longest_name_fits_PostgreSQLs_63()
    {
        var capability = new string('a', PgRole.MaxCapabilityLength);

        Assert.Equal(63, PgRole.Create(capability, RoleType.DdlRole).Name.Length);
        Assert.Throws<ArgumentException>(() => PgRole.Create(capability + "a", RoleType.RuntimeRole));
    }

    [Fact]
    public void An_unknown_type_is_refused() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => PgRole.Create("incident", (RoleType)3));

    [Fact]
    public void Equal_by_value() =>
        Assert.Equal(PgRole.Create("incident", RoleType.DdlRole), PgRole.Create("incident", RoleType.DdlRole));

    [Fact]
    public void The_schema_refuses_a_DDL_role() =>
        Assert.Throws<ArgumentException>(() => new GenerationHistorySchema(PgRole.Create("incident", RoleType.DdlRole)));
}
