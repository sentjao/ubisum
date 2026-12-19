using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The capability's data sources (Kernel spec 5.9, 5.11).</summary>
public sealed class DataSourcePlanTests
{
    [Fact]
    public void Equal_ports_make_one_data_source()
    {
        var database = Database(pooledPort: 5432, directPort: 5432);

        Assert.Equal(DataSourceLayout.One, DataSourcePlan.LayoutOf(database));
    }

    [Fact]
    public void Different_ports_make_a_pooled_and_a_direct_data_source()
    {
        var database = Database(pooledPort: 6432, directPort: 5432);

        Assert.Equal(DataSourceLayout.PooledAndDirect, DataSourcePlan.LayoutOf(database));
    }

    [Fact]
    public void The_pooled_data_source_signs_in_as_the_runtime_role_with_two_connections_at_most()
    {
        var pooled = new NpgsqlConnectionStringBuilder(
            DataSourcePlan.PooledConnectionString(Database(pooledPort: 5432, directPort: 5432)));

        Assert.Equal("pg.example", pooled.Host);
        Assert.Equal(5432, pooled.Port);
        Assert.Equal("ubisum_device_telemetry", pooled.Database);
        Assert.Equal("id_device_telemetry", pooled.Username);
        Assert.Equal("secret", pooled.Password);
        Assert.True(pooled.Pooling);
        Assert.Equal(2, pooled.MaxPoolSize);
        Assert.False(pooled.NoResetOnClose);
    }

    [Fact]
    public void Through_PgBouncer_the_pooled_connection_is_not_reset_and_the_direct_one_is()
    {
        var database = Database(pooledPort: 6432, directPort: 5432);
        var pooled = new NpgsqlConnectionStringBuilder(DataSourcePlan.PooledConnectionString(database));
        var direct = new NpgsqlConnectionStringBuilder(DataSourcePlan.DirectConnectionString(database));

        Assert.Equal(6432, pooled.Port);
        Assert.True(pooled.NoResetOnClose);
        Assert.Equal(5432, direct.Port);
        Assert.False(direct.NoResetOnClose);
        Assert.Equal(2, direct.MaxPoolSize);
    }

    [Fact]
    public void The_password_mode_is_supported()
    {
        Assert.Null(DataSourcePlan.FindUnsupported(Database(pooledPort: 5432, directPort: 5432)));
    }

    [Fact]
    public void The_Entra_token_is_not_supported_yet()
    {
        var database = DatabaseSettings.Read("incident", Sections.Of(("Server", "pg"), ("ClientId", "c-1")));

        Assert.Contains("not supported yet", DataSourcePlan.FindUnsupported(database), StringComparison.Ordinal);
    }

    private static CapabilityDatabase Database(int pooledPort, int directPort) =>
        DatabaseSettings.Read(
            "device-telemetry",
            Sections.Of(
                ("Server", "pg.example"),
                ("PooledPort", pooledPort.ToString(System.Globalization.CultureInfo.InvariantCulture)),
                ("DirectPort", directPort.ToString(System.Globalization.CultureInfo.InvariantCulture)),
                ("Authentication", "Password"),
                ("Password", "secret")));
}
