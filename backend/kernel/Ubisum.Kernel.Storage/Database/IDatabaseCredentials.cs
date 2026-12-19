using Azure.Core;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Where a capability's Entra token comes from (Kernel spec 5.7): Azure's credential of the managed identity with this
/// client id. The boundary with Azure, so a test registers its own (the author, 19.12: "an integration test with moq of
/// Token"); the host keeps the default, <see cref="ManagedIdentityCredentials"/>.
/// </summary>
public interface IDatabaseCredentials
{
    /// <summary>The credential of the user-assigned managed identity <paramref name="clientId"/>.</summary>
    TokenCredential For(string clientId);
}
