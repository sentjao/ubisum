namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>A unit test's host configuration, as Azure's variables would give it: nothing in it is ever connected to.</summary>
internal static class HostSettings
{
    public const string Stamp = "20261216T0700000000000Z";

    /// <summary>The process's generation, as our Bicep and the platform set it.</summary>
    public static KeyValuePair<string, string?>[] Generation =>
    [
        new(GenerationSettings.Stamp, Stamp),
        new(GenerationSettings.Revision, "core--g1"),
        new(GenerationSettings.PlatformRevision, "core--g1"),
        new(GenerationSettings.AppVersion, "1.0.0"),
    ];

    /// <summary>A usable database section in the Password mode, as the environment's variables would give it.</summary>
    public static (string Key, string Value)[] DatabaseSection(string key, string server = "localhost") =>
    [
        ($"Capabilities:{key}:Database:Server", server),
        ($"Capabilities:{key}:Database:Authentication", "Password"),
        ($"Capabilities:{key}:Database:Password", "secret"),
        ($"Capabilities:{key}:Database:Ddl:Password", "ddl-secret"),
    ];

    /// <summary>The generation and the sections, as a configuration's in-memory collection takes them.</summary>
    public static KeyValuePair<string, string?>[] With(params (string Key, string Value)[] settings) =>
        [.. Generation, .. settings.Select(setting => KeyValuePair.Create<string, string?>(setting.Key, setting.Value))];
}
