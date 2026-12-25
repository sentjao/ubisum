using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The DDL identity's credential from the sub-section <c>Ddl</c> (Kernel spec 5.7; row 1.12b, point 1; the author,
/// 20.12): each refusal by Storage's exception, naming the key.
/// </summary>
public sealed class DdlSettingsTests
{
    private const string _database = "Capabilities:incident:Database";

    [Fact]
    public void In_the_EntraToken_mode_the_DDL_identity_is_its_own_client_id()
    {
        var ddl = Read(("ClientId", "client-runtime"), ("Ddl:ClientId", "client-ddl"));

        Assert.Equal("client-ddl", ddl.ClientId);
        Assert.Null(ddl.Password);
        Assert.Equal("id_incident_ddl", ddl.Role.Name);
        Assert.Equal($"{_database}:Ddl", ddl.Path);
    }

    [Fact]
    public void In_the_Password_mode_the_DDL_role_has_its_own_password_never_shown()
    {
        var ddl = Read(("Authentication", "Password"), ("Password", "runtime-secret"), ("Ddl:Password", "ddl-secret"));

        Assert.Equal("ddl-secret", ddl.Password);
        Assert.Equal($"{_database}:Ddl: db.test:5432, ubisum_incident as id_incident_ddl, Password", ddl.ToString());
    }

    [Fact]
    public void EntraToken_without_a_DDL_client_id_is_refused() =>
        AssertRefused(
            $"The authentication mode in {_database} is EntraToken (set or by default), but no ClientId was supplied " +
            $"for the DDL identity ({_database}:Ddl:ClientId)",
            ("ClientId", "client-runtime"));

    [Fact]
    public void A_DDL_password_beside_EntraToken_is_refused() =>
        AssertRefused(
            $"The authentication mode in {_database} is EntraToken (set or by default), but a Password is set for the " +
            $"DDL identity ({_database}:Ddl:Password): remove it, or set {_database}:Authentication to Password",
            ("ClientId", "client-runtime"),
            ("Ddl:ClientId", "client-ddl"),
            ("Ddl:Password", "ddl-secret"));

    [Fact]
    public void Password_without_a_DDL_password_is_refused() =>
        AssertRefused(
            $"The authentication mode in {_database} is Password, but no Password was supplied for the DDL role " +
            $"({_database}:Ddl:Password)",
            ("Authentication", "Password"),
            ("Password", "runtime-secret"));

    [Fact]
    public void One_client_id_for_both_roles_is_refused() =>
        AssertRefused(
            $"{_database}:Ddl:ClientId is the runtime's ClientId ({_database}:ClientId): the DDL identity is another " +
            "managed identity (Kernel spec 5.7)",
            ("ClientId", "client-one"),
            ("Ddl:ClientId", "client-one"));

    private static void AssertRefused(string expected, params (string Key, string Value)[] settings)
    {
        var refused = Assert.Throws<InvalidDatabaseSettingsException>(() => Read(settings));
        Assert.Equal(expected, refused.Message);
    }

    private static CapabilityDdlDatabase Read(params (string Key, string Value)[] settings)
    {
        var configuration = new ConfigurationBuilder()
            .AddInMemoryCollection(
            [
                KeyValuePair.Create<string, string?>($"{_database}:Server", "db.test"),
                .. settings.Select(setting => KeyValuePair.Create<string, string?>($"{_database}:{setting.Key}", setting.Value)),
            ])
            .Build();
        var section = configuration.GetSection(_database);
        return DdlSettings.Read(DatabaseSettings.Read("incident", section), section);
    }
}
