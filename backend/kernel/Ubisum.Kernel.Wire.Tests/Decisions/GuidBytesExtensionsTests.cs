using System.Text.Json;
using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// GUID ↔ 16 bytes (Kernel spec 2.9) against the spec's fixed vector, written here as literals, so that neither the code
/// nor the shared file can move it alone (code review 1, comment 3). The vector shared with the firmware,
/// <c>contracts/device/samples/protocol/v1/vectors/kid-guid.json</c>, is linked, not copied, and checked against the
/// same literals: an edit of it by either side fails here.
/// </summary>
public class GuidBytesExtensionsTests
{
    private const string Text = "7e57de71-ce00-4000-8000-000000000001";
    private const string WireRfc9562 = "7e57de71ce0040008000000000000001";
    private const string DotnetToByteArrayWrong = "71de577e00ce00408000000000000001";

    [Fact]
    public void A_GUID_gives_its_RFC_9562_bytes() =>
        Assert.Equal(WireRfc9562, Convert.ToHexStringLower(Guid.Parse(Text).ToBigEndianBytes()));

    [Fact]
    public void RFC_9562_bytes_give_their_GUID() =>
        Assert.Equal(Guid.Parse(Text), Convert.FromHexString(WireRfc9562).ToBigEndianGuid());

#pragma warning disable UBI0003 // Microsoft's layout on purpose: the vector's wrong bytes (Kernel spec 2.9)
    [Fact]
    public void Microsoft_s_layout_is_the_vector_s_wrong_one() =>
        Assert.Equal(DotnetToByteArrayWrong, Convert.ToHexStringLower(Guid.Parse(Text).ToByteArray()));
#pragma warning restore UBI0003

    [Fact]
    public void A_protobuf_like_span_gives_the_same_GUID()
    {
        ReadOnlySpan<byte> span = Convert.FromHexString(WireRfc9562);
        Assert.Equal(Guid.Parse(Text), span.ToBigEndianGuid());
    }

    [Theory]
    [InlineData(0)]
    [InlineData(15)]
    [InlineData(17)]
    public void Bytes_of_another_length_are_refused(int length) =>
        Assert.Throws<ArgumentException>(() => new byte[length].ToBigEndianGuid());

    [Fact]
    public void The_vector_shared_with_the_firmware_is_the_spec_s()
    {
        var shared = JsonSerializer.Deserialize<KidGuidVector>(
            File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "DeviceVectors", "kid-guid.json")), WireJson.Options)!;

        Assert.Equal(new KidGuidVector(Text, WireRfc9562, DotnetToByteArrayWrong), shared);
    }

    private sealed record KidGuidVector(
        [property: JsonPropertyName("text")] string Text,
        [property: JsonPropertyName("wire_rfc9562")] string WireRfc9562,
        [property: JsonPropertyName("dotnet_to_byte_array_wrong")] string DotnetToByteArrayWrong);
}
