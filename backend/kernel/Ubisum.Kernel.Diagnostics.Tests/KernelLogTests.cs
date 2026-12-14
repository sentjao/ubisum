using Microsoft.Extensions.Logging;
using static Ubisum.Kernel.Diagnostics.Tests.Samples;

namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>The outcome line (Kernel spec 8.2 item 3).</summary>
public sealed class KernelLogTests
{
    [Fact]
    public void One_line_with_the_envelopes_IDs()
    {
        var log = new CapturingLogger();

        log.Handled("device-connectivity", Input, Outcome.Accepted, TimeSpan.FromMilliseconds(12));

        var line = Assert.Single(log.Lines);
        Assert.Equal(LogLevel.Information, line.Level);
        Assert.Equal(
            $"device-connectivity handled {typeof(Heartbeat).FullName} {HeartbeatId.Value}: Accepted in 00:00:00.0120000",
            line.Text);
        Assert.Equal(HeartbeatId.Value, line.Fields["MessageId"]);
        Assert.Equal(BatchId.Value, line.Fields["CorrelationId"]);
        Assert.Equal(BatchId.Value, line.Fields["CausationId"]);
        Assert.Equal(Input.Actor.ToString(), line.Fields["Actor"]);
        Assert.Equal(Outcome.Accepted, line.Fields["Outcome"]);
    }

    [Fact]
    public void A_refusal_is_not_an_error() // 8.3 item 1
    {
        var log = new CapturingLogger();

        log.Handled("incident", Input, Outcome.Refused, TimeSpan.Zero);

        Assert.Equal(LogLevel.Information, Assert.Single(log.Lines).Level);
    }

    private sealed class CapturingLogger : ILogger
    {
        public List<(LogLevel Level, string Text, Dictionary<string, object?> Fields)> Lines { get; } = [];

        public IDisposable? BeginScope<TState>(TState state) where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception, Func<TState, Exception?, string> formatter)
        {
            var fields = state is IEnumerable<KeyValuePair<string, object?>> pairs
                ? pairs.ToDictionary(p => char.ToUpperInvariant(p.Key[0]) + p.Key[1..], p => p.Value)
                : [];
            Lines.Add((logLevel, formatter(state, exception), fields));
        }
    }
}
