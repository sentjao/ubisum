using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The capability's data source (Kernel spec 5.9, 5.11).</summary>
public sealed class DataSourcePlanTests
{
    [Fact]
    public void The_data_source_signs_in_as_the_runtime_role_with_two_connections_at_most()
    {
        var database = DatabaseSettings.Read(
            "device-telemetry",
            Sections.Of(("Server", "pg.example"), ("Authentication", "Password"), ("Password", "secret")));

        var connection = new NpgsqlConnectionStringBuilder(DataSourcePlan.ConnectionString(database));

        Assert.Equal("pg.example", connection.Host);
        Assert.Equal(5432, connection.Port);
        Assert.Equal("ubisum_device_telemetry", connection.Database);
        Assert.Equal("id_device_telemetry", connection.Username);
        Assert.Equal("secret", connection.Password);
        Assert.True(connection.Pooling);
        Assert.Equal(2, connection.MaxPoolSize);
    }

    [Fact]
    public void In_the_EntraToken_mode_the_string_has_no_password()
    {
        var database = DatabaseSettings.Read("incident", Sections.Of(("Server", "pg"), ("ClientId", "c-1")));

        var connection = new NpgsqlConnectionStringBuilder(DataSourcePlan.ConnectionString(database));

        Assert.Null(connection.Password);
        Assert.Equal("id_incident", connection.Username);
    }
}
