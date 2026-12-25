using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>One host's log lines, every category's — level, event, text and exception — for the tests to assert and await.</summary>
internal sealed class ListLoggerProvider : ILoggerProvider
{
    private static readonly TimeSpan _patience = TimeSpan.FromSeconds(30);

    private readonly List<LogLine> _lines = [];

    public IReadOnlyList<LogLine> Lines
    {
        get
        {
            lock (_lines)
            {
                return [.. _lines];
            }
        }
    }

    public ILogger CreateLogger(string categoryName) => new Logger(this);

    public void Dispose()
    {
    }

    /// <summary>The first line that <paramref name="matches"/>, once it is written; fails after 30 s.</summary>
    public async Task<LogLine> WaitForAsync(Func<LogLine, bool> matches)
    {
        var deadline = DateTime.UtcNow + _patience;
        while (DateTime.UtcNow < deadline)
        {
            if (Lines.FirstOrDefault(matches) is { } line)
            {
                return line;
            }

            await Task.Delay(50, TestContext.Current.CancellationToken);
        }

        throw new TimeoutException($"no such line within {_patience}:\n{string.Join('\n', Lines)}");
    }

    /// <summary>The lease's admission: Active after its own activation, or admitted by a switch or a shared try (4.11).</summary>
    public Task<LogLine> WaitUntilAdmittedAsync() => WaitForAsync(line => line.EventId is 4181 or 4142 or 4143);

    public bool IsAdmitted => Lines.Any(line => line.EventId is 4181 or 4142 or 4143);

    private void Add(LogLine line)
    {
        lock (_lines)
        {
            _lines.Add(line);
        }
    }

    private sealed class Logger(ListLoggerProvider provider) : ILogger
    {
        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(
            LogLevel logLevel,
            EventId eventId,
            TState state,
            Exception? exception,
            Func<TState, Exception?, string> formatter) =>
            provider.Add(new LogLine(logLevel, eventId.Id, formatter(state, exception), exception));
    }
}

/// <summary>One log line.</summary>
internal sealed record LogLine(LogLevel Level, int EventId, string Text, Exception? Exception)
{
    public override string ToString() => $"{Level} {EventId} {Text} {Exception?.GetType().Name}";
}
