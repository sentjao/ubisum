using Azure.Identity;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>The credential's choice (Kernel spec 5.7): the capability's own managed identity, not the default chain.</summary>
public sealed class ManagedIdentityCredentialsTests
{
    [Fact]
    public void The_credential_is_the_managed_identitys()
    {
        Assert.IsType<ManagedIdentityCredential>(new ManagedIdentityCredentials().For("c-1"));
    }
}
