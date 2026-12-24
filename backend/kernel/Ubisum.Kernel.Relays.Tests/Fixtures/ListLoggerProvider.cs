using System.Collections.Concurrent;
using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>The relays' own lines, for the tests to read.</summary>
internal sealed class ListLoggerProvider : ILoggerProvider
{
    private readonly ConcurrentQueue<LogLine> _lines = new();

    /// <summary>The lines of one event that name <paramref name="part"/>.</summary>
    public IEnumerable<LogLine> Of(int eventId, string part) =>
        _lines.Where(line => line.EventId == eventId && line.Text.Contains(part, StringComparison.Ordinal));

    public ILogger CreateLogger(string categoryName) => new Logger(_lines);

    public void Dispose()
    {
    }

    private sealed class Logger(ConcurrentQueue<LogLine> lines) : ILogger
    {
        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(
            LogLevel logLevel, EventId eventId, TState state, Exception? exception, Func<TState, Exception?, string> formatter) =>
            lines.Enqueue(new LogLine(logLevel, eventId.Id, formatter(state, exception), exception));
    }
}

/// <summary>One log line.</summary>
internal sealed record LogLine(LogLevel Level, int EventId, string Text, Exception? Exception);
