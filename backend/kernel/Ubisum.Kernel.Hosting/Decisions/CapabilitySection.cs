using Microsoft.Extensions.Configuration;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability's configuration section (Kernel spec 1.9; the author, 19.12): <c>Capabilities:&lt;key&gt;</c>, the key
/// its name with <c>-</c> written <c>_</c> — the rule that names its database and roles (5.7). Its database section is
/// <c>Capabilities:&lt;key&gt;:Database</c>; in Azure, <c>Capabilities__device_connectivity__Database__ClientId</c>.
/// </summary>
internal static class CapabilitySection
{
    /// <summary>The root of every capability's section.</summary>
    public const string Root = "Capabilities";

    /// <summary>The database's section inside a capability's (5.7).</summary>
    public const string Database = "Database";

    /// <summary>
    /// <c>device-connectivity</c> → <c>device_connectivity</c>: a hyphen in an environment variable's name is not
    /// portable, so letters, digits and <c>_</c> only.
    /// </summary>
    public static string Key(string capability) => capability.Replace('-', '_');

    /// <summary><c>device-connectivity</c> → <c>Capabilities:device_connectivity:Database</c>.</summary>
    public static string DatabasePath(string capability) => ConfigurationPath.Combine(Root, Key(capability), Database);
}
