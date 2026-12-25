using Azure.Core;
using Moq;
using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The Entra token as the password, taken at each opening (Kernel spec 5.7).</summary>
public sealed class EntraTokenPasswordTests
{
    private static readonly AccessToken _token = new("the-token", DateTimeOffset.UtcNow.AddHours(1));

    [Fact]
    public async Task An_asynchronous_opening_takes_the_token_for_PostgreSQL()
    {
        var credential = new Mock<TokenCredential>();
        credential
            .Setup(c => c.GetTokenAsync(It.IsAny<TokenRequestContext>(), It.IsAny<CancellationToken>()))
            .ReturnsAsync(_token);
        var cancellation = TestContext.Current.CancellationToken;

        var password = await new EntraTokenPassword(credential.Object).TakeAsync(Settings(), cancellation);

        Assert.Equal("the-token", password);
        credential.Verify(c => c.GetTokenAsync(ForPostgreSql(), cancellation), Times.Once);
    }

    [Fact]
    public void A_synchronous_opening_takes_the_token_for_PostgreSQL()
    {
        var credential = new Mock<TokenCredential>();
        credential
            .Setup(c => c.GetToken(It.IsAny<TokenRequestContext>(), It.IsAny<CancellationToken>()))
            .Returns(_token);

        var password = new EntraTokenPassword(credential.Object).Take(Settings());

        Assert.Equal("the-token", password);
        credential.Verify(c => c.GetToken(ForPostgreSql(), It.IsAny<CancellationToken>()), Times.Once);
    }

    [Fact]
    public void The_scope_is_Azure_Database_for_PostgreSQLs()
    {
        Assert.Equal("https://ossrdbms-aad.database.windows.net/.default", DataSourcePlan.EntraTokenScope);
    }

    private static NpgsqlConnectionStringBuilder Settings() => new() { Host = "pg", Username = "id_incident" };

    private static TokenRequestContext ForPostgreSql() =>
        It.Is<TokenRequestContext>(request => request.Scopes.Single() == DataSourcePlan.EntraTokenScope);
}
