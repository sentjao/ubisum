using System.Diagnostics.CodeAnalysis;

namespace Ubisum.Kernel;

/// <summary>
/// Reads the envelope's headers one by one and remembers the bad ones, so that one exception names them all (Kernel spec
/// 2.8 path 3, item 4). A bad header gives its type's default, which <see cref="ThrowIfAnyIsBad"/> never lets out.
/// </summary>
internal sealed class EnvelopeHeaderReader(Func<string, IReadOnlyList<string?>> valuesOf)
{
    private readonly List<BadHeader> _badHeaders = [];

    /// <summary>One of <c>UbiHeaderFormat</c>'s <c>TryParse…</c>.</summary>
    public delegate bool TryParse<T>([NotNullWhen(true)] string? value, [NotNullWhen(true)] out T? parsed);

    public T Required<T>(string name, TryParse<T> tryParse) =>
        valuesOf(name) is { Count: > 0 } values ? Parsed(name, values, tryParse) : Bad<T>(name, HeaderProblem.Missing);

    public T? Optional<T>(string name, TryParse<T> tryParse) where T : class =>
        valuesOf(name) is { Count: > 0 } values ? Parsed(name, values, tryParse) : null;

    public void ThrowIfAnyIsBad()
    {
        if (_badHeaders.Count > 0)
        {
            throw new MalformedEnvelopeException(_badHeaders);
        }
    }

    /// <summary>A repeated header is malformed, also with equal values.</summary>
    private T Parsed<T>(string name, IReadOnlyList<string?> values, TryParse<T> tryParse) =>
        values.Count == 1 && tryParse(values[0], out var parsed) ? parsed : Bad<T>(name, HeaderProblem.Malformed);

    private T Bad<T>(string name, HeaderProblem problem)
    {
        _badHeaders.Add(new BadHeader(name, problem));
        return default!;
    }
}
