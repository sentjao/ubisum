using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// Reads the DDL identity's credential from the sub-section <c>Ddl</c> of a capability's database section (Kernel spec
/// 5.7; row 1.12b, point 1; the author, 20.12). Pure: it reads values and opens nothing. Refused at <c>AddCapability</c>,
/// by Storage's <see cref="InvalidDatabaseSettingsException"/>, naming the key, as the runtime role's section is:
/// <list type="table">
/// <listheader><term>The database's <c>Authentication</c></term><description>Requires; refused when</description></listheader>
/// <item><term>absent or <c>EntraToken</c></term><description><c>Ddl:ClientId</c>; it is missing, a <c>Ddl:Password</c>
/// is set, or it is the runtime's <c>ClientId</c></description></item>
/// <item><term><c>Password</c></term><description><c>Ddl:Password</c>; it is missing</description></item>
/// </list>
/// </summary>
internal static class DdlSettings
{
    /// <summary>The sub-section inside the capability's database section.</summary>
    public const string Section = "Ddl";

    /// <param name="runtime">The capability's database as Storage read it from <paramref name="database"/>.</param>
    /// <param name="database">The capability's database section.</param>
    public static CapabilityDdlDatabase Read(CapabilityDatabase runtime, IConfigurationSection database)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        ArgumentNullException.ThrowIfNull(database);
        var section = database.GetSection(Section);
        var ddl = new CapabilityDdlDatabase
        {
            Runtime = runtime,
            Path = section.Path,
            ClientId = Value(section, "ClientId"),
            Password = Value(section, "Password"),
        };
        if (FindRefusal(ddl) is { } refusal)
        {
            throw new InvalidDatabaseSettingsException(refusal);
        }

        return ddl;
    }

    /// <summary>Why the DDL identity's credential cannot be used, or null when it can.</summary>
    public static string? FindRefusal(CapabilityDdlDatabase ddl) =>
        ddl.Authentication switch
        {
            DatabaseAuthenticationMode.EntraToken when ddl.ClientId is null =>
                $"The authentication mode in {ddl.Runtime.Path} is EntraToken (set or by default), but no ClientId was " +
                $"supplied for the DDL identity ({ddl.Path}:ClientId)",
            DatabaseAuthenticationMode.EntraToken when ddl.Password is not null =>
                $"The authentication mode in {ddl.Runtime.Path} is EntraToken (set or by default), but a Password is " +
                $"set for the DDL identity ({ddl.Path}:Password): remove it, or set {ddl.Runtime.Path}:Authentication " +
                "to Password",
            DatabaseAuthenticationMode.EntraToken when ddl.ClientId == ddl.Runtime.ClientId =>
                $"{ddl.Path}:ClientId is the runtime's ClientId ({ddl.Runtime.Path}:ClientId): the DDL identity is " +
                "another managed identity (Kernel spec 5.7)",
            DatabaseAuthenticationMode.Password when ddl.Password is null =>
                $"The authentication mode in {ddl.Runtime.Path} is Password, but no Password was supplied for the DDL " +
                $"role ({ddl.Path}:Password)",
            _ => null,
        };

    /// <summary>A value, or null when it is absent or blank.</summary>
    private static string? Value(IConfigurationSection section, string key) =>
        string.IsNullOrWhiteSpace(section[key]) ? null : section[key];
}
