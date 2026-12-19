namespace Ubisum.Kernel.Wire.Tests;

/// <summary>A fixed <see cref="MessageId"/> for a test, from its text — as one arrives on the wire.</summary>
internal static class TestIds
{
    public static MessageId Id(string text) =>
        MessageId.TryParse(text, out var id) ? id : throw new ArgumentException($"Not an Id: '{text}'.", nameof(text));
}
