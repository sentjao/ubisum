namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The capability's database section (Kernel spec 5.7, "Two authentication modes"; 5.11).</summary>
public sealed class DatabaseSettingsTests
{
    [Fact]
    public void An_absent_mode_is_the_Entra_token()
    {
        var database = DatabaseSettings.Read("incident", Sections.Of(("Server", "pg"), ("ClientId", "c-1")));

        Assert.Equal(DatabaseAuthentication.EntraToken, database.Authentication);
        Assert.Equal("c-1", database.ClientId);
    }

    [Fact]
    public void The_names_follow_the_capability_and_the_ports_default_to_PostgreSQLs()
    {
        var database = DatabaseSettings.Read("device-telemetry", Sections.WithPassword("pg.example"));

        Assert.Equal("pg.example", database.Server);
        Assert.Equal(5432, database.PooledPort);
        Assert.Equal(5432, database.DirectPort);
        Assert.Equal("ubisum_device_telemetry", database.DatabaseName);
        Assert.Equal("id_device_telemetry", database.RuntimeRole.Name);
        Assert.Equal(Sections.Path, database.Path);
    }

    [Fact]
    public void The_ports_are_read()
    {
        var database = DatabaseSettings.Read(
            "incident",
            Sections.Of(
                ("Server", "pg"), ("PooledPort", "6432"), ("DirectPort", "5432"),
                ("Authentication", "Password"), ("Password", "secret")));

        Assert.Equal(6432, database.PooledPort);
        Assert.Equal(5432, database.DirectPort);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("EntraToken")]
    public void The_Entra_token_without_a_client_id_is_refused(string? mode)
    {
        var refused = Refused(("Server", "pg"), ("Authentication", mode));

        Assert.Contains($"The authentication mode in {Sections.Path} is EntraToken (set or by default)", refused);
        Assert.Contains($"{Sections.Path}:ClientId", refused);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("EntraToken")]
    public void A_password_beside_the_Entra_token_is_refused_not_ignored(string? mode)
    {
        var refused = Refused(("Server", "pg"), ("Authentication", mode), ("ClientId", "c-1"), ("Password", "secret"));

        Assert.Contains($"{Sections.Path}:Password", refused);
    }

    [Fact]
    public void The_password_mode_without_a_password_is_refused()
    {
        var refused = Refused(("Server", "pg"), ("Authentication", "Password"), ("Password", " "));

        Assert.Contains($"The authentication mode in {Sections.Path} is Password, but no Password", refused);
    }

    [Fact]
    public void The_password_mode_with_a_password_is_read()
    {
        var database = DatabaseSettings.Read("incident", Sections.WithPassword());

        Assert.Equal(DatabaseAuthentication.Password, database.Authentication);
        Assert.Equal("secret", database.Password);
    }

    [Theory]
    [InlineData("password")]
    [InlineData("2")]
    [InlineData("Entra")]
    public void Another_mode_is_refused(string mode)
    {
        var refused = Refused(("Server", "pg"), ("Authentication", mode), ("Password", "secret"));

        Assert.Contains($"{Sections.Path}:Authentication is \"{mode}\"", refused);
    }

    [Fact]
    public void A_section_without_a_server_is_refused()
    {
        var refused = Refused(("Authentication", "Password"), ("Password", "secret"));

        Assert.Contains($"{Sections.Path} has no Server", refused);
    }

    [Theory]
    [InlineData("abc")]
    [InlineData("0")]
    [InlineData("65536")]
    [InlineData("-1")]
    public void A_port_out_of_range_is_refused(string port)
    {
        var refused = Refused(("Server", "pg"), ("PooledPort", port), ("Authentication", "Password"), ("Password", "s"));

        Assert.Contains($"{Sections.Path}:PooledPort is \"{port}\"", refused);
    }

    [Fact]
    public void A_capability_name_out_of_the_rule_is_refused()
    {
        Assert.Throws<ArgumentException>(() => DatabaseSettings.Read("Incident", Sections.WithPassword()));
    }

    [Fact]
    public void Its_text_never_shows_the_password()
    {
        var database = DatabaseSettings.Read("incident", Sections.WithPassword());

        Assert.DoesNotContain("secret", database.ToString(), StringComparison.Ordinal);
    }

    private static string Refused(params (string Key, string? Value)[] values) =>
        Assert.Throws<InvalidDatabaseSettingsException>(() => DatabaseSettings.Read("incident", Sections.Of(values)))
            .Message;
}
