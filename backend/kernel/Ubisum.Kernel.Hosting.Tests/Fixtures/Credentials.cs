using Azure.Core;
using Moq;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>The tests' Entra credentials: a strict mock that gives one token for PostgreSQL's scope.</summary>
internal static class Credentials
{
    public static Mock<TokenCredential> Giving(string token)
    {
        var credential = new Mock<TokenCredential>(MockBehavior.Strict);
        credential
            .Setup(c => c.GetTokenAsync(
                It.Is<TokenRequestContext>(request => request.Scopes.SequenceEqual(new[] { DataSourcePlan.EntraTokenScope })),
                It.IsAny<CancellationToken>()))
            .ReturnsAsync(new AccessToken(token, DateTimeOffset.UtcNow.AddHours(1)));
        return credential;
    }
}
