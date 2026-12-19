using Microsoft.Extensions.Configuration;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>A capability's database section, from in-memory values, at the path <see cref="Path"/>.</summary>
internal static class Sections
{
    public const string Path = "Ubisum:Capabilities:incident:Database";

    public static IConfigurationSection Of(params (string Key, string? Value)[] values) =>
        new ConfigurationBuilder()
            .AddInMemoryCollection(values.Select(v => KeyValuePair.Create($"{Path}:{v.Key}", v.Value)))
            .Build()
            .GetSection(Path);

    /// <summary>A usable section in the Password mode.</summary>
    public static IConfigurationSection WithPassword(string server = "localhost") =>
        Of(("Server", server), ("Authentication", "Password"), ("Password", "secret"));
}
