using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Protobuf.Tests;

/// <summary>A logger that keeps its lines, each with its text and its attributes, for the tests to read.</summary>
internal sealed class ListLogger : ILogger
{
    public List<LogLine> Lines { get; } = [];

    public IDisposable? BeginScope<TState>(TState state)
        where TState : notnull => null;

    public bool IsEnabled(LogLevel logLevel) =>
        true;

    public void Log<TState>(
        LogLevel logLevel,
        EventId eventId,
        TState state,
        Exception? exception,
        Func<TState, Exception?, string> formatter)
    {
        var attributes = (IEnumerable<KeyValuePair<string, object?>>)state!;
        Lines.Add(new LogLine(formatter(state, exception), attributes.ToDictionary()));
    }
}

/// <summary>One log line.</summary>
internal sealed record LogLine(string Text, IReadOnlyDictionary<string, object?> Attributes);
