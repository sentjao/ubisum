using Microsoft.Extensions.Logging;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// A replica process's log lines at Information and above, one per stdout line - <c>LOG &lt;level&gt; &lt;category&gt;: &lt;text&gt;</c> -
/// for the scenario that started it (<see cref="Program"/>).
/// </summary>
public sealed class StdoutLogs(TextWriter output) : ILoggerProvider
{
    private readonly Lock _lock = new();

    public ILogger CreateLogger(string categoryName) => new Writing(this, categoryName);

    public void Dispose()
    {
    }

    /// <summary>One line, whole - the lines of parallel threads never interleave.</summary>
    public void Write(string line)
    {
        lock (_lock)
        {
            output.WriteLine(line.ReplaceLineEndings(" "));
            output.Flush();
        }
    }

    private sealed class Writing(StdoutLogs logs, string category) : ILogger
    {
        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => logLevel >= LogLevel.Information && logLevel < LogLevel.None;

        public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception, Func<TState, Exception?, string> formatter)
        {
            var text = formatter(state, exception) + (exception is null ? "" : $" ({exception.GetType().Name}: {exception.Message})");
            logs.Write($"LOG {logLevel} {category}: {text}");
        }
    }
}
