using Azure.Core;
using Moq;
using Npgsql;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The lease's connection string (Kernel spec 5.7; the author, 19.12): the capability's runtime role as its data source
/// has it; in the EntraToken mode with one token as its password.
/// </summary>
public sealed class LeaseConnectionStringsTests
{
    [Fact]
    public async Task In_the_Password_mode_the_configured_password_and_no_credential()
    {
        var credentials = new Mock<IDatabaseCredentials>(MockBehavior.Strict);
        var database = Database(DatabaseAuthenticationMode.Password, password: "secret");

        var text = await new LeaseConnectionStrings(credentials.Object).ForAsync(database, TestContext.Current.CancellationToken);

        var settings = new NpgsqlConnectionStringBuilder(text);
        Assert.Equal(("db.test", 5432, "ubisum_incident", "id_incident", "secret"), (settings.Host, settings.Port, settings.Database, settings.Username, settings.Password));
    }

    [Fact]
    public async Task In_the_EntraToken_mode_the_identitys_token_is_the_password()
    {
        var credential = new Mock<TokenCredential>(MockBehavior.Strict);
        credential
            .Setup(c => c.GetTokenAsync(
                It.Is<TokenRequestContext>(request => request.Scopes.SequenceEqual(new[] { DataSourcePlan.EntraTokenScope })),
                It.IsAny<CancellationToken>()))
            .ReturnsAsync(new AccessToken("the-token", DateTimeOffset.UtcNow.AddHours(1)));
        var credentials = new Mock<IDatabaseCredentials>(MockBehavior.Strict);
        credentials.Setup(c => c.For("client-1")).Returns(credential.Object);
        var database = Database(DatabaseAuthenticationMode.EntraToken, clientId: "client-1");

        var text = await new LeaseConnectionStrings(credentials.Object).ForAsync(database, TestContext.Current.CancellationToken);

        var settings = new NpgsqlConnectionStringBuilder(text);
        Assert.Equal(("id_incident", "the-token"), (settings.Username, settings.Password));
        credential.Verify(c => c.GetTokenAsync(It.IsAny<TokenRequestContext>(), It.IsAny<CancellationToken>()), Times.Once);
    }

    private static CapabilityDatabase Database(
        DatabaseAuthenticationMode authentication,
        string? clientId = null,
        string? password = null) =>
        new()
        {
            Capability = "incident",
            Path = "Capabilities:incident:Database",
            Server = "db.test",
            Port = 5432,
            Authentication = authentication,
            ClientId = clientId,
            Password = password,
        };
}
