using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>A logger that keeps its lines — level, event, text and exception — for the tests to assert.</summary>
internal sealed class ListLogger<T> : ILogger<T>
{
    private readonly List<(LogLevel Level, int EventId, string Text, Exception? Exception)> _lines = [];

    /// <summary>Run before each line is kept, inside the code that writes it.</summary>
    public Action? Writing { get; set; }

    public IReadOnlyList<(LogLevel Level, int EventId, string Text, Exception? Exception)> Lines
    {
        get
        {
            lock (_lines)
            {
                return [.. _lines];
            }
        }
    }

    public IDisposable? BeginScope<TState>(TState state)
        where TState : notnull => null;

    public bool IsEnabled(LogLevel logLevel) => true;

    public void Log<TState>(
        LogLevel logLevel,
        EventId eventId,
        TState state,
        Exception? exception,
        Func<TState, Exception?, string> formatter)
    {
        Writing?.Invoke();
        lock (_lines)
        {
            _lines.Add((logLevel, eventId.Id, formatter(state, exception), exception));
        }
    }
}
