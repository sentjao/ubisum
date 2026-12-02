using System.Collections.Concurrent;
using Microsoft.Extensions.Logging;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>One log line of a host.</summary>
public sealed record LogLine(DateTimeOffset At, string Node, LogLevel Level, string Category, string Text);

/// <summary>Every log line of a scenario's hosts at Information and above - what Wolverine says while the gate is closed.</summary>
public sealed class LogRecorder(string node, LogLevel minimum = LogLevel.Information) : ILoggerProvider
{
    private readonly ConcurrentQueue<LogLine> _lines = new();

    public IReadOnlyList<LogLine> Lines => [.. _lines];

    public ILogger CreateLogger(string categoryName) => new Recording(this, categoryName);

    public void Dispose()
    {
    }

    private sealed class Recording(LogRecorder recorder, string category) : ILogger
    {
        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => logLevel >= recorder.Minimum;

        public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception, Func<TState, Exception?, string> formatter)
        {
            var text = formatter(state, exception) + (exception is null ? "" : $" ({exception.GetType().Name}: {exception.Message})");
            recorder._lines.Enqueue(new LogLine(DateTimeOffset.UtcNow, recorder.Node, logLevel, category, text));
        }
    }

    private string Node => node;

    private LogLevel Minimum => minimum;
}
