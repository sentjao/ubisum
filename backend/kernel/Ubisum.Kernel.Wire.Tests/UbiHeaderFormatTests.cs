namespace Ubisum.Kernel.Wire.Tests;

public class UbiHeaderFormatTests
{
    private static readonly MessageId SomeId = MessageId.Received(Guid.Parse("0f8fad5b-d9cb-469f-a165-70867728950e"));

    [Fact]
    public void An_id_is_written_as_lowercase_D() =>
        Assert.Equal("0f8fad5b-d9cb-469f-a165-70867728950e", UbiHeaderFormat.FormatId(SomeId));

    [Fact]
    public void An_id_crosses_the_wire_unchanged()
    {
        Assert.True(UbiHeaderFormat.TryParseId(UbiHeaderFormat.FormatId(SomeId), out var parsed));
        Assert.Equal(SomeId, parsed);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("")]
    [InlineData("0F8FAD5B-D9CB-469F-A165-70867728950E")]
    [InlineData("{0f8fad5b-d9cb-469f-a165-70867728950e}")]
    [InlineData("0f8fad5bd9cb469fa16570867728950e")]
    [InlineData(" 0f8fad5b-d9cb-469f-a165-70867728950e")]
    public void An_id_in_another_form_is_refused(string? value) =>
        Assert.False(UbiHeaderFormat.TryParseId(value, out _));

    [Fact]
    public void The_receipt_time_is_written_in_UTC_with_milliseconds()
    {
        var inJerusalem = new DateTimeOffset(2026, 12, 3, 14, 0, 0, 123, TimeSpan.FromHours(2));

        Assert.Equal("2026-12-03T12:00:00.123Z", UbiHeaderFormat.FormatReceivedAt(inJerusalem));
    }

    [Fact]
    public void The_receipt_time_crosses_the_wire_unchanged()
    {
        var receivedAt = new DateTimeOffset(2026, 12, 3, 12, 0, 0, 123, TimeSpan.Zero);

        var parsed = Parsed<DateTimeOffset>(
            UbiHeaderFormat.TryParseReceivedAt, UbiHeaderFormat.FormatReceivedAt(receivedAt));

        Assert.Equal(receivedAt, parsed);
        Assert.Equal(TimeSpan.Zero, parsed.Offset);
    }

    [Fact]
    public void A_receipt_time_finer_than_a_millisecond_is_a_programming_error() =>
        Assert.Throws<ArgumentException>(() => UbiHeaderFormat.FormatReceivedAt(
            new DateTimeOffset(2026, 12, 3, 12, 0, 0, 123, TimeSpan.Zero).AddTicks(1)));

    [Theory]
    [InlineData(null)]
    [InlineData("2026-12-03T12:00:00Z")]
    [InlineData("2026-12-03T12:00:00.1234Z")]
    [InlineData("2026-12-03T12:00:00.123")]
    [InlineData("2026-12-03T14:00:00.123+02:00")]
    [InlineData("2026-12-03 12:00:00.123Z")]
    public void A_receipt_time_in_another_form_is_refused(string? value) =>
        Assert.False(UbiHeaderFormat.TryParseReceivedAt(value, out _));

    [Theory]
    [InlineData(1, "1")]
    [InlineData(12, "12")]
    public void A_contract_version_crosses_the_wire_unchanged(int version, string onTheWire)
    {
        Assert.Equal(onTheWire, UbiHeaderFormat.FormatContractVersion(version));
        Assert.Equal(version, Parsed<int>(UbiHeaderFormat.TryParseContractVersion, onTheWire));
    }

    [Fact]
    public void A_contract_version_below_1_is_a_programming_error() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => UbiHeaderFormat.FormatContractVersion(0));

    [Theory]
    [InlineData(null)]
    [InlineData("0")]
    [InlineData("-1")]
    [InlineData("+1")]
    [InlineData("01")]
    [InlineData(" 1")]
    [InlineData("1.0")]
    public void A_contract_version_in_another_form_is_refused(string? value) =>
        Assert.False(UbiHeaderFormat.TryParseContractVersion(value, out _));

    [Fact]
    public void A_request_hash_crosses_the_wire_unchanged()
    {
        var hash = Enumerable.Range(0, 32).Select(i => (byte)(i * 7)).ToArray();

        var onTheWire = UbiHeaderFormat.FormatRequestHash(hash);

        Assert.Equal(64, onTheWire.Length);
        Assert.True(UbiHeaderFormat.TryParseRequestHash(onTheWire, out var parsed));
        Assert.Equal(hash, parsed);
    }

    [Fact]
    public void A_request_hash_not_32_bytes_long_is_a_programming_error() =>
        Assert.Throws<ArgumentException>(() => UbiHeaderFormat.FormatRequestHash(new byte[31]));

    [Theory]
    [InlineData(null)]
    [InlineData("00")]
    [InlineData("000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F")]
    [InlineData("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1g")]
    public void A_request_hash_in_another_form_is_refused(string? value) =>
        Assert.False(UbiHeaderFormat.TryParseRequestHash(value, out _));

    private delegate bool TryParse<T>(string? value, out T parsed);

    private static T Parsed<T>(TryParse<T> tryParse, string value)
    {
        Assert.True(tryParse(value, out var parsed), $"'{value}' was refused.");
        return parsed;
    }
}
