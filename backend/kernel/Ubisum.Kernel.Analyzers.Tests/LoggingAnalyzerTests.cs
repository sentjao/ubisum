namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// UBI0005, a log line at <c>Information</c> or above only through <c>[LoggerMessage]</c> (Kernel spec 8.1 item 2; the
/// author, 14.12: "we shall not write a method for each trace message"). The code is compiled against the real
/// <c>Microsoft.Extensions.Logging.Abstractions</c>.
/// </summary>
public class LoggingAnalyzerTests : AnalyzerTests<LoggingAnalyzer>
{
    private const string _unknown = "a level not known at compile time";

    [Theory]
    [InlineData("LogInformation", "Information")]
    [InlineData("LogWarning", "Warning")]
    [InlineData("LogError", "Error")]
    [InlineData("LogCritical", "Critical")]
    public Task A_line_at_Information_or_above_by_hand_is_refused(string method, string level) =>
        Verify($$"""
            using Microsoft.Extensions.Logging;

            class C
            {
                void Write(ILogger log, int id) => {|#0:log.{{method}}("Closed {Id}", id)|};
            }
            """,
            Error(0, method, level));

    [Fact]
    public Task Log_with_a_constant_level_of_Information_or_above_is_refused() =>
        Verify("""
            using System;
            using Microsoft.Extensions.Logging;

            class C
            {
                void Write(ILogger log, Exception e)
                {
                    {|#0:log.Log(LogLevel.Information, "Closed")|};
                    {|#1:log.Log(LogLevel.Error, e, "Failed")|};
                    {|#2:log.Log(LogLevel.Warning, new EventId(1), 5, null, (s, _) => s.ToString())|};
                }
            }
            """,
            Error(0, "Log", "Information"),
            Error(1, "Log", "Error"),
            Error(2, "Log", "Warning"));

    [Fact]
    public Task Log_with_a_level_not_known_at_compile_time_is_refused() =>
        Verify("""
            using Microsoft.Extensions.Logging;

            class C
            {
                void Write(ILogger log, LogLevel level)
                {
                    {|#0:log.Log(level, "Closed")|};
                    {|#1:log.Log(level, new EventId(1), 5, null, (s, _) => s.ToString())|};
                }
            }
            """,
            Error(0, "Log", _unknown),
            Error(1, "Log", _unknown));

    [Fact]
    public Task A_typed_logger_and_a_loggers_own_Log_are_refused() =>
        Verify("""
            using System;
            using Microsoft.Extensions.Logging;

            class C
            {
                void Typed(ILogger<C> log) => {|#0:log.LogWarning("Late")|};

                void Own(MyLogger log) => {|#1:log.Log(LogLevel.Critical, new EventId(1), 5, null, (s, _) => s.ToString())|};
            }

            class MyLogger : ILogger
            {
                public IDisposable BeginScope<TState>(TState state) where TState : notnull => null!;
                public bool IsEnabled(LogLevel logLevel) => true;
                public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception, Func<TState, Exception?, string> formatter) { }
            }
            """,
            Error(0, "LogWarning", "Warning"),
            Error(1, "Log", "Critical"));

    [Fact]
    public Task A_method_group_is_refused() =>
        Verify("""
            using System;
            using Microsoft.Extensions.Logging;

            class C
            {
                Action<string, object[]> Write(ILogger log) => {|#0:log.LogInformation|};
            }
            """,
            Error(0, "LogInformation", "Information"));

    [Fact]
    public Task Trace_and_Debug_pass() =>
        Verify("""
            using Microsoft.Extensions.Logging;

            class C
            {
                void Write(ILogger log, int seq)
                {
                    log.LogTrace("Item {Seq}", seq);
                    log.LogDebug("Item {Seq}", seq);
                    log.Log(LogLevel.Debug, "Item {Seq}", seq);
                    log.Log(LogLevel.Trace, new EventId(1), 5, null, (s, _) => s.ToString());
                    log.Log(LogLevel.None, "Nothing");
                }
            }
            """);

    [Fact]
    public Task A_LoggerMessage_line_passes() =>
        Verify("""
            using Microsoft.Extensions.Logging;

            static partial class IncidentLog
            {
                [LoggerMessage(Level = LogLevel.Warning, Message = "Close refused for incident {IncidentId}")]
                public static partial void CloseRefused(this ILogger log, int incidentId);

                public static partial void CloseRefused(this ILogger log, int incidentId) { }
            }

            class C
            {
                void Write(ILogger log) => log.CloseRefused(7);
            }
            """);
}
