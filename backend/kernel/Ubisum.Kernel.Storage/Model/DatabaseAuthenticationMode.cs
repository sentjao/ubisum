namespace Ubisum.Kernel.Storage;

/// <summary>
/// How a capability's data sources sign in to PostgreSQL (Kernel spec 5.7, "Two authentication modes"; the author,
/// 19.12). Named in the capability's database section as <c>Authentication</c>; an absent value is
/// <see cref="EntraToken"/>.
/// </summary>
public enum DatabaseAuthenticationMode
{
    /// <summary>
    /// The identity's Entra token (<c>ClientId</c>): every Azure environment — dev, integration, prod. The default.
    /// </summary>
    EntraToken = 1,

    /// <summary>
    /// A password (<c>Password</c>): PostgreSQL in Docker — the author's PC and the tests, never an environment.
    /// </summary>
    Password = 2,
}
