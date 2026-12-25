using System.Security.Cryptography;

namespace Ubisum.Kernel.Protobuf.Tests;

/// <summary>
/// The package's validate.proto is an unchanged copy from the protovalidate module that the device contract pins
/// (Kernel spec 6.9 item 2).
/// </summary>
public class ValidateProtoTests
{
    private const string _commit = "511051f7f4374c3ca873b53ae68a9288";
    private const string _sha256 =
        "39f6496bef0a622be188703bd3db2ed23b3e4b5c2da27b121b88947f311d3448";

    private const string _howToRenew =
        "contracts/device/buf.lock pins another protovalidate: run 'buf export' in contracts/device, "
        + "copy buf/validate/validate.proto into Ubisum.Kernel.Protobuf/Protos, "
        + "and write both values here.";

    [Fact]
    public void TheCopyIsOfTheModulePinnedByTheDeviceContract()
    {
        var pinned = File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Pinned", "buf.lock"));

        Assert.True(pinned.Contains($"commit: {_commit}", StringComparison.Ordinal), _howToRenew);
    }

    [Fact]
    public void TheCopyIsUnchanged()
    {
        var path = Path.Combine(AppContext.BaseDirectory, "Pinned", "validate.proto");
        var copy = File.ReadAllBytes(path);

        Assert.Equal(_sha256, Convert.ToHexStringLower(SHA256.HashData(copy)));
    }
}
