using Microsoft.Extensions.Configuration;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The process's generation from the host's configuration (Kernel spec 4.11, "The generation"; the author, 19.12):
/// under the variables' own names, each required value refused by its key.
/// </summary>
public sealed class GenerationSettingsTests
{
    private const string _stamp = "20261216T0700000000000Z";

    [Fact]
    public void The_generation_is_read_under_the_variables_own_names()
    {
        var generation = GenerationSettings.Read(ConfigurationWith());

        Assert.Equal(new OwnGeneration(GenerationStamp.Parse(_stamp), "core--g1", "core--g1-platform", "1.4.2"), generation);
    }

    [Theory]
    [InlineData(GenerationSettings.Stamp)]
    [InlineData(GenerationSettings.Revision)]
    [InlineData(GenerationSettings.PlatformRevision)]
    [InlineData(GenerationSettings.AppVersion)]
    public void A_missing_value_is_refused_naming_its_key(string key)
    {
        var refused = Assert.Throws<InvalidGenerationSettingsException>(
            () => GenerationSettings.Read(ConfigurationWith((key, null))));

        Assert.Equal(
            $"The process's generation has no {key}: in Azure our Bicep or the platform sets it, elsewhere the host's " +
            "configuration (Kernel spec 4.11)",
            refused.Message);
    }

    [Fact]
    public void A_blank_value_is_missing()
    {
        var refused = Assert.Throws<InvalidGenerationSettingsException>(
            () => GenerationSettings.Read(ConfigurationWith((GenerationSettings.Revision, " "))));

        Assert.StartsWith("The process's generation has no KERNEL_REVISION", refused.Message, StringComparison.Ordinal);
    }

    [Theory]
    [InlineData("2026-12-16T07:00:00Z")]
    [InlineData("20261216T070000Z")]
    public void A_stamp_in_another_format_is_refused(string stamp)
    {
        var refused = Assert.Throws<InvalidGenerationSettingsException>(
            () => GenerationSettings.Read(ConfigurationWith((GenerationSettings.Stamp, stamp))));

        Assert.Equal(
            $"KERNEL_GENERATION is \"{stamp}\": a stamp is the deployment's time as yyyyMMddTHHmmssfffffffZ " +
            "(Kernel spec 4.11)",
            refused.Message);
    }

    [Fact]
    public void The_replica_name_is_the_platforms()
    {
        var name = GenerationSettings.ReadReplicaName(
            ConfigurationWith((GenerationSettings.ReplicaName, "core--g1-7d9c8b5f4-x2x9q")),
            "machine");

        Assert.Equal("core--g1-7d9c8b5f4-x2x9q", name);
    }

    [Fact]
    public void Without_the_platform_the_replica_name_is_the_machines()
    {
        Assert.Equal("machine", GenerationSettings.ReadReplicaName(ConfigurationWith(), "machine"));
    }

    // A complete generation, as Azure's variables give it, with some values changed or removed (null).
    private static IConfiguration ConfigurationWith(params (string Key, string? Value)[] changes)
    {
        var values = new Dictionary<string, string?>
        {
            [GenerationSettings.Stamp] = _stamp,
            [GenerationSettings.Revision] = "core--g1",
            [GenerationSettings.PlatformRevision] = "core--g1-platform",
            [GenerationSettings.AppVersion] = "1.4.2",
        };
        foreach (var (key, value) in changes)
        {
            values[key] = value;
        }

        return new ConfigurationBuilder().AddInMemoryCollection(values).Build();
    }
}
