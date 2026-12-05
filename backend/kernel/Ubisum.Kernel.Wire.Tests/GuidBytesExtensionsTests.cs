using System.Text.Json;
using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// GUID ↔ 16 bytes (Kernel spec 2.9) against the vector shared with the firmware,
/// <c>contracts/device/samples/protocol/v1/vectors/kid-guid.json</c> — linked, not copied, so a change there runs
/// and fails these tests.
/// </summary>
public class GuidBytesExtensionsTests
{
    private static readonly KidGuidVector Vector = JsonSerializer.Deserialize<KidGuidVector>(
        File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "DeviceVectors", "kid-guid.json")), WireJson.Options)!;

    [Fact]
    public void A_GUID_gives_the_wire_bytes_of_the_shared_vector() =>
        Assert.Equal(Vector.WireRfc9562, Convert.ToHexStringLower(Guid.Parse(Vector.Text).ToBigEndianBytes()));

    [Fact]
    public void The_wire_bytes_of_the_shared_vector_give_the_GUID() =>
        Assert.Equal(Guid.Parse(Vector.Text), Convert.FromHexString(Vector.WireRfc9562).ToBigEndianGuid());

#pragma warning disable UBI0003 // Microsoft's layout on purpose: the shared vector's wrong bytes (Kernel spec 2.9)
    [Fact]
    public void Microsoft_s_layout_is_the_vector_s_wrong_one() =>
        Assert.Equal(Vector.DotnetToByteArrayWrong, Convert.ToHexStringLower(Guid.Parse(Vector.Text).ToByteArray()));
#pragma warning restore UBI0003

    [Fact]
    public void A_protobuf_like_span_gives_the_same_GUID()
    {
        ReadOnlySpan<byte> span = Convert.FromHexString(Vector.WireRfc9562);
        Assert.Equal(Guid.Parse(Vector.Text), span.ToBigEndianGuid());
    }

    [Theory]
    [InlineData(0)]
    [InlineData(15)]
    [InlineData(17)]
    public void Bytes_of_another_length_are_refused(int length) =>
        Assert.Throws<ArgumentException>(() => new byte[length].ToBigEndianGuid());

    private sealed record KidGuidVector(
        [property: JsonPropertyName("text")] string Text,
        [property: JsonPropertyName("wire_rfc9562")] string WireRfc9562,
        [property: JsonPropertyName("dotnet_to_byte_array_wrong")] string DotnetToByteArrayWrong);
}
