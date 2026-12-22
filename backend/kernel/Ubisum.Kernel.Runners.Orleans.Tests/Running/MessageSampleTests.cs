using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>
/// The surrogate's binary sample (Kernel spec 1.4, 2.8, 7.5): the fixed message gives exactly the committed bytes, and
/// they give the message back. The files in Samples/ are never edited; a new form gets a new file beside the old.
/// </summary>
public sealed class MessageSampleTests : IDisposable
{
    private readonly Wire _wire = new();

    private static byte[] Sample => File.ReadAllBytes(Path.Combine(AppContext.BaseDirectory, "Samples", "message.v1.bin"));

    public void Dispose() => _wire.Dispose();

    [Fact]
    public void The_fixed_message_gives_exactly_the_committed_bytes() =>
        Assert.Equal(Convert.ToHexString(Sample), Convert.ToHexString(_wire.Write(Messages.Full)));

    [Fact]
    public void The_committed_bytes_give_the_fixed_message_back() =>
        Messages.AssertSame(Messages.Full, _wire.Read<Message<DoorReported>>(Sample));
}
