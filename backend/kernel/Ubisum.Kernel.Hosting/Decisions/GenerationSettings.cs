using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// Reads the process's generation from the host's configuration (Kernel spec 4.11, "The generation", items 1–2; the
/// author, 19.12), under the environment variables' own names: the Generic Host adds environment variables unprefixed,
/// so Azure (our Bicep and the platform), a local run (Aspire's AppHost, user-secrets) and a test (in memory) take one
/// path. Pure: it reads values and opens nothing. A missing value or a stamp in another format refuses the start at
/// registration, naming the key.
/// </summary>
internal static class GenerationSettings
{
    /// <summary>The stamp, the deployment's time as <c>yyyyMMddTHHmmssfffffffZ</c>: our Bicep's.</summary>
    public const string Stamp = "KERNEL_GENERATION";

    /// <summary>The revision's name as our Bicep derived it from the stamp.</summary>
    public const string Revision = "KERNEL_REVISION";

    /// <summary>The image tag: our Bicep's.</summary>
    public const string AppVersion = "KERNEL_APP_VERSION";

    /// <summary>The revision's name as the platform gave it.</summary>
    public const string PlatformRevision = "CONTAINER_APP_REVISION";

    /// <summary>The replica's name as the platform gave it; absent, the machine's name.</summary>
    public const string ReplicaName = "CONTAINER_APP_REPLICA_NAME";

    /// <summary>The replica's own generation: four values, each required.</summary>
    public static OwnGeneration Read(IConfiguration configuration) =>
        new(
            ReadStamp(configuration),
            Revision: Required(configuration, Revision),
            PlatformRevision: Required(configuration, PlatformRevision),
            AppVersion: Required(configuration, AppVersion));

    /// <summary>The platform's replica name, or <paramref name="machineName"/> without the platform.</summary>
    public static string ReadReplicaName(IConfiguration configuration, string machineName) =>
        Value(configuration, ReplicaName) ?? machineName;

    private static GenerationStamp ReadStamp(IConfiguration configuration)
    {
        var text = Required(configuration, Stamp);
        try
        {
            return GenerationStamp.Parse(text);
        }
        catch (FormatException)
        {
            throw new InvalidGenerationSettingsException(
                $"{Stamp} is \"{text}\": a stamp is the deployment's time as yyyyMMddTHHmmssfffffffZ (Kernel spec 4.11)");
        }
    }

    private static string Required(IConfiguration configuration, string key) =>
        Value(configuration, key)
        ?? throw new InvalidGenerationSettingsException(
            $"The process's generation has no {key}: in Azure our Bicep or the platform sets it, elsewhere the host's " +
            "configuration (Kernel spec 4.11)");

    /// <summary>A value, or null when it is absent or blank.</summary>
    private static string? Value(IConfiguration configuration, string key) =>
        string.IsNullOrWhiteSpace(configuration[key]) ? null : configuration[key];
}
