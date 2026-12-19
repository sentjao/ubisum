using System.Globalization;
using Microsoft.Extensions.Configuration;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Reads a capability's database section (Kernel spec 5.6 item 5, 5.7, 5.11): <c>Server</c>, <c>Port</c> (5432 by
/// default), <c>Authentication</c> and its credential. Pure: it reads the
/// section's values and opens nothing. A section that cannot be used refuses the start with its path (the author, 19.12):
/// <list type="table">
/// <listheader><term><c>Authentication</c></term><description>Requires; refused when</description></listheader>
/// <item><term>absent or <c>EntraToken</c></term><description><c>ClientId</c>; it is missing, or a <c>Password</c> is set (never silently ignored)</description></item>
/// <item><term><c>Password</c></term><description><c>Password</c>; it is missing</description></item>
/// </list>
/// </summary>
public static class DatabaseSettings
{
    /// <summary>PostgreSQL's port: the default (5.11).</summary>
    public const int PostgreSqlPort = 5432;

    /// <param name="capability">The capability's name as in its IDs (2.5).</param>
    /// <param name="section">The capability's database section; its path is named in every refusal.</param>
    public static CapabilityDatabase Read(string capability, IConfigurationSection section)
    {
        ArgumentNullException.ThrowIfNull(section);
        var authentication = ReadAuthentication(section);
        var database = new CapabilityDatabase
        {
            Capability = capability,
            Path = section.Path,
            Server = Required(section, "Server"),
            Port = ReadPort(section, "Port"),
            Authentication = authentication,
            ClientId = Value(section, "ClientId"),
            Password = Value(section, "Password"),
        };
        _ = database.RuntimeRole;   // the capability's name checked by the one rule (5.7)
        ThrowIfRefused(database);
        return database;
    }

    private static void ThrowIfRefused(CapabilityDatabase database)
    {
        var refusal = FindRefusal(database);
        if (refusal is not null)
        {
            throw new InvalidDatabaseSettingsException(refusal);
        }
    }

    /// <summary>Why the section's credentials cannot be used, or null when they can.</summary>
    internal static string? FindRefusal(CapabilityDatabase database) =>
        database.Authentication switch
        {
            DatabaseAuthenticationMode.EntraToken when database.ClientId is null =>
                $"The authentication mode in {database.Path} is EntraToken (set or by default), but no ClientId was " +
                $"supplied ({database.Path}:ClientId)",
            DatabaseAuthenticationMode.EntraToken when database.Password is not null =>
                $"The authentication mode in {database.Path} is EntraToken (set or by default), but a Password is set " +
                $"({database.Path}:Password): remove it, or set {database.Path}:Authentication to Password",
            DatabaseAuthenticationMode.Password when database.Password is null =>
                $"The authentication mode in {database.Path} is Password, but no Password was supplied " +
                $"({database.Path}:Password)",
            _ => null,
        };

    private static DatabaseAuthenticationMode ReadAuthentication(IConfigurationSection section) =>
        Value(section, "Authentication") switch
        {
            null => DatabaseAuthenticationMode.EntraToken,
            "EntraToken" => DatabaseAuthenticationMode.EntraToken,
            "Password" => DatabaseAuthenticationMode.Password,
            var other => throw new InvalidDatabaseSettingsException(
                $"The authentication mode in {section.Path}:Authentication is \"{other}\": it must be EntraToken or " +
                "Password, or absent for EntraToken"),
        };

    private static int ReadPort(IConfigurationSection section, string key)
    {
        var text = Value(section, key);
        if (text is null)
        {
            return PostgreSqlPort;
        }

        if (!int.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var port) || port is < 1 or > 65535)
        {
            throw new InvalidDatabaseSettingsException(
                $"{section.Path}:{key} is \"{text}\": a port is a number from 1 to 65535");
        }

        return port;
    }

    private static string Required(IConfigurationSection section, string key) =>
        Value(section, key)
        ?? throw new InvalidDatabaseSettingsException($"The database section {section.Path} has no {key}");

    /// <summary>A value, or null when it is absent or blank.</summary>
    private static string? Value(IConfigurationSection section, string key) =>
        string.IsNullOrWhiteSpace(section[key]) ? null : section[key];
}
