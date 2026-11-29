using Npgsql;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>The capability's roles and connection strings (Kernel spec 5.7), and the quoting of DDL text - pure.</summary>
public class CapabilityRolesTests
{
    private const string Server = "Host=db;Port=5432;Username=postgres;Password=admin;Database=postgres";

    [Fact]
    public void TheReplicasConnectAsTheRuntimeRoleToTheCapabilitysDatabase()
    {
        var runtime = new NpgsqlConnectionStringBuilder(CapabilityRoles.Lease.RuntimeConnectionString(Server));

        Assert.Equal(("db", "lease", "id-lease", "spike"), (runtime.Host, runtime.Database, runtime.Username, runtime.Password));
    }

    [Fact]
    public void TheAdministratorKeepsItsLoginInTheCapabilitysDatabase()
    {
        var admin = new NpgsqlConnectionStringBuilder(CapabilityRoles.Lease.AdminConnectionString(Server));

        Assert.Equal(("lease", "postgres", "admin"), (admin.Database, admin.Username, admin.Password));
    }

    [Theory]
    [InlineData("id-lease", "\"id-lease\"")]
    [InlineData("a\"b", "\"a\"\"b\"")]
    public void AnIdentifierIsQuotedItsInnerQuoteDoubled(string name, string quoted) =>
        Assert.Equal(quoted, PgQuote.Identifier(name));

    [Fact]
    public void ALiteralIsQuotedItsInnerQuoteDoubled() => Assert.Equal("'it''s'", PgQuote.Literal("it's"));
}
