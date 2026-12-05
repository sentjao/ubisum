namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// UBI0004, <c>MessageId.FromStorage</c> only in the Kernel (rule 6, Kernel spec 1.4 item 2, 2.4; the author, 05.12:
/// "FromStorage ok"). The code is compiled against the real <c>Ubisum.Kernel.Wire</c>.
/// </summary>
public class FromStorageAnalyzerTests : AnalyzerTests<FromStorageAnalyzer>
{
    private const string Code = """
        using System;
        using Ubisum.Kernel.Wire;

        class C
        {
            MessageId Read(Guid stored) => {|#0:MessageId.FromStorage(stored)|};
        }
        """;

    [Fact]
    public Task A_host_is_refused() =>
        Verify(Code, Error(0));

    [Fact]
    public Task A_contract_is_refused() =>
        VerifyIn("Ubisum.DeviceConnectivity.Contracts", Code, Error(0));

    [Theory]
    [InlineData("Ubisum.Kernel.Wire")]
    [InlineData("Ubisum.Kernel.Orleans")]
    [InlineData("Ubisum.Kernel.Wire.Tests")]
    public Task A_Kernel_assembly_passes(string assembly) =>
        VerifyIn(assembly, Code.Replace("{|#0:", "").Replace("|}", ""));

    [Fact]
    public Task Computing_or_parsing_an_Id_passes() =>
        Verify("""
            using System;
            using Ubisum.Kernel.Wire;

            class C
            {
                MessageId Computed(Guid deviceId) => Ids.DeviceBatch(deviceId, 1);
                bool Parsed(string text, out MessageId? id) => MessageId.TryParse(text, out id);
            }
            """);
}
