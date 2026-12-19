using Azure.Core;
using Azure.Identity;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The capability's own managed identity, by its client id (Kernel spec 5.7). Not <c>DefaultAzureCredential</c>: one
/// container carries several identities. The credential keeps its token in its own cache and renews it before it
/// expires.
/// </summary>
public sealed class ManagedIdentityCredentials : IDatabaseCredentials
{
    public TokenCredential For(string clientId) =>
        new ManagedIdentityCredential(ManagedIdentityId.FromUserAssignedClientId(clientId));
}
