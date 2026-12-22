using Microsoft.Extensions.DependencyInjection;
using Orleans.Serialization;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>
/// Orleans' serializer alone, no silo. Two of them, as two silos: the reader shares nothing with the writer but the
/// bytes. A local call would prove less — it only copies, and passes where the bytes fail.
/// </summary>
internal sealed class Wire : IDisposable
{
    private readonly ServiceProvider _writer = Services();

    private readonly ServiceProvider _reader = Services();

    public byte[] Write<T>(T value) => _writer.GetRequiredService<Serializer>().SerializeToArray(value);

    public T Read<T>(byte[] bytes) => _reader.GetRequiredService<Serializer>().Deserialize<T>(bytes)!;

    public T Cross<T>(T value) => Read<T>(Write(value));

    public void Dispose()
    {
        _writer.Dispose();
        _reader.Dispose();
    }

    private static ServiceProvider Services() => new ServiceCollection().AddGrainCalls().BuildServiceProvider();
}
