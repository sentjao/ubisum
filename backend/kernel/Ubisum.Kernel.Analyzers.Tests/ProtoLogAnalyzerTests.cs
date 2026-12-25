using Microsoft.CodeAnalysis.Testing;

namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// UBI0006, a protobuf message in a log only through <c>ForLog()</c>, never turned into a string (Kernel spec 6.10 item
/// 3; the author, 25.12). The code is compiled against the real <c>Google.Protobuf</c> and
/// <c>Microsoft.Extensions.Logging.Abstractions</c>.
/// </summary>
public class ProtoLogAnalyzerTests : AnalyzerTests<ProtoLogAnalyzer>
{
    private const string _useForLog = "use message.ForLog()";
    private const string _logTheHolder = "log the message that holds the list, by its ForLog()";

    private const string _logTheParts = "log its parts one by one, a message by its ForLog()";

    private const string _usings = """
        using System;
        using System.Collections.Generic;
        using System.Linq;
        using System.Text;
        using Google.Protobuf;
        using Google.Protobuf.Collections;
        using Google.Protobuf.Reflection;
        using Microsoft.Extensions.Logging;

        """;

    /// <summary>The messages of the tests, shaped as protoc's classes, and <c>ForLog()</c> as the Kernel's.</summary>
    private const string _protocol = """


        abstract class Message : IMessage
        {
            public MessageDescriptor Descriptor => null!;
            public int CalculateSize() => 0;
            public void MergeFrom(CodedInputStream input) { }
            public void WriteTo(CodedOutputStream output) { }
        }

        sealed class Position : Message
        {
            public string DeviceId { get; set; } = "";
            public RepeatedField<Cell> Cells { get; } = new();
        }

        sealed class Cell : Message { }

        sealed class RedactedMessage { }

        static class ProtoLogExtensions
        {
            public static RedactedMessage ForLog(this IMessage message) => new();
        }
        """;

    /// <summary>
    /// The method's body is the generator's, marked <c>[GeneratedCode]</c>, as in a real build: Roslyn then hides the
    /// method from an analyzer that asks for methods.
    /// </summary>
    [Fact]
    public Task A_LoggerMessage_line_with_a_message_or_a_list_as_a_parameter_is_refused() =>
        VerifyBesideGenerated(
            """
            using Google.Protobuf.Collections;
            using Microsoft.Extensions.Logging;

            static partial class PositionLog
            {
                [System.CodeDom.Compiler.GeneratedCode("Microsoft.Extensions.Logging.Generators", "10.0.16")]
                public static partial void RejectedWarn(
                    this ILogger log, string deviceId, Position position, RepeatedField<Cell> cells) { }
            }
            """,
            _usings + """
            static partial class PositionLog
            {
                [LoggerMessage(Level = LogLevel.Warning, Message = "Rejected from {DeviceId}: {Position}, {Cells}")]
                public static partial void RejectedWarn(
                    this ILogger log, string deviceId, Position {|#0:position|}, RepeatedField<Cell> {|#1:cells|});
            }
            """ + _protocol,
            One(0, "Position"),
            List(1, "RepeatedField<Cell>"));

    [Fact]
    public Task A_message_given_to_a_LoggerMessage_line_as_an_object_is_refused() =>
        VerifyMessages("""
            static partial class PositionLog
            {
                [LoggerMessage(Level = LogLevel.Warning, Message = "Rejected: {Position}")]
                static partial void RejectedWarn(this ILogger log, object position);

                static void Write(ILogger log, Position position) => log.RejectedWarn({|#0:position|});
            }
            """,
            One(0, "Position"));

    [Fact]
    public Task A_message_given_to_a_log_call_written_by_hand_is_refused() =>
        VerifyMessages("""
            class C
            {
                void Write(ILogger<C> log, Position position, IMessage any)
                {
                    log.LogDebug("From {DeviceId}: {Position}, {Any}", position.DeviceId, {|#0:position|}, {|#1:any|});
                    log.LogTrace("Cells {Cells}", {|#2:position.Cells|});
                    log.LogDebug("Position {Position}", new object[] { {|#3:position|} });
                    log.Log(LogLevel.Debug, new EventId(1), {|#4:position|}, null, (_, _) => "");
                    using var scope = log.BeginScope({|#5:position|});
                }
            }
            """,
            One(0, "Position"),
            One(1, "IMessage"),
            List(2, "RepeatedField<Cell>"),
            One(3, "Position"),
            One(4, "Position"),
            One(5, "Position"));

    [Fact]
    public Task A_message_in_a_line_defined_by_hand_is_refused() =>
        VerifyMessages("""
            class C
            {
                static readonly Action<ILogger, Position, Exception?> Rejected =
                    {|#0:LoggerMessage.Define<Position>(LogLevel.Warning, new EventId(1), "Rejected: {Position}")|};
            }
            """,
            One(0, "Position"));

    [Fact]
    public Task A_message_in_an_interpolated_string_is_refused() =>
        VerifyMessages("""
            class C
            {
                string Text(Position position) => $"{position.DeviceId}: {{|#0:position|}}, {{|#1:position.Cells|},10}";

                void Append(StringBuilder text, Position position) => text.Append($"{{|#2:position|}}");
            }
            """,
            One(0, "Position"),
            List(1, "RepeatedField<Cell>"),
            One(2, "Position"));

    [Fact]
    public Task A_message_added_to_a_string_is_refused() =>
        VerifyMessages("""
            class C
            {
                string Text(Position position)
                {
                    var text = "Position " + {|#0:position|} + ", cells " + {|#1:position.Cells|};
                    text += {|#2:position|};
                    return text;
                }
            }
            """,
            One(0, "Position"),
            List(1, "RepeatedField<Cell>"),
            One(2, "Position"));

    [Fact]
    public Task A_message_given_to_the_methods_of_string_is_refused() =>
        VerifyMessages("""
            class C
            {
                void Write(Position position, int a)
                {
                    _ = string.Format("{0}", {|#0:position|});
                    _ = string.Format("{0} {1} {2} {3}", a, a, a, {|#1:position|});
                    _ = string.Concat({|#2:position|}, a);
                    _ = string.Join(", ", {|#3:position.Cells|});
                }
            }
            """,
            One(0, "Position"),
            One(1, "Position"),
            One(2, "Position"),
            List(3, "RepeatedField<Cell>"));

    [Fact]
    public Task ToString_on_a_message_or_a_list_is_refused() =>
        VerifyMessages("""
            class C
            {
                void Write(Position position, Position? maybe, IMessage any, List<Cell> cells)
                {
                    _ = {|#0:position|}.ToString();
                    _ = {|#1:maybe|}?.ToString();
                    _ = {|#2:any|}.ToString();
                    _ = {|#3:position.Cells|}.ToString();
                    _ = {|#4:cells|}.ToString();
                    Func<string?> later = {|#5:position|}.ToString;
                }
            }
            """,
            One(0, "Position"),
            One(1, "Position"),
            One(2, "IMessage"),
            List(3, "RepeatedField<Cell>"),
            List(4, "List<Cell>"),
            One(5, "Position"));

    [Fact]
    public Task A_message_behind_a_type_parameter_is_refused() =>
        VerifyMessages("""
            class C
            {
                string Text<T>(T message, IEnumerable<T> list) where T : class, IMessage =>
                    $"{{|#0:message|}} {{|#1:list|}}";
            }
            """,
            One(0, "T"),
            List(1, "IEnumerable<T>"));

    [Fact]
    public Task A_message_under_a_conversion_or_in_a_branch_is_refused() =>
        VerifyMessages("""
            class C
            {
                void Write(ILogger log, Position? position, bool known)
                {
                    log.LogDebug("{Position}", (object?){|#0:position|});
                    log.LogDebug("{Position}", known ? {|#1:position|} : "none");
                    log.LogDebug("{Position}", (object?){|#2:position|} ?? "none");
                    log.LogDebug("{Position}", known switch { true => {|#3:position|}, false => "none" });
                }
            }
            """,
            One(0, "Position"),
            One(1, "Position"),
            One(2, "Position"),
            One(3, "Position"));

    [Fact]
    public Task A_record_a_tuple_or_an_anonymous_object_that_holds_a_message_is_refused() =>
        VerifyMessages("""
            record Seen(string DeviceId, Position Position);

            record struct Scan(RepeatedField<Cell> Cells);

            class C
            {
                void Write(ILogger log, Seen seen, Scan scan, Position position)
                {
                    log.LogDebug("Seen {Seen}", {|#0:seen|});
                    _ = $"{{|#1:scan|}}";
                    _ = "Seen " + {|#2:("D-1", position)|};
                    log.LogDebug("Seen {Seen}", {|#3:new { Id = 1, position }|});
                    _ = {|#4:seen|}.ToString();
                }
            }
            """,
            Holder(0, "Seen"),
            Holder(1, "Scan"),
            Holder(2, "(string, Position position)"),
            Holder(3, "<anonymous type: int Id, Position position>"),
            Holder(4, "Seen"));

    [Fact]
    public Task A_message_deeper_in_a_record_is_refused() =>
        VerifyMessages("""
            record Seen(string DeviceId, Position? Position);

            record SeenAgain(string DeviceId, Position? Position, int Times) : Seen(DeviceId, Position);

            sealed record Late(string DeviceId, Position? Position) : Seen(DeviceId, Position);

            record Envelope(Guid Id, Late? Payload);

            class C
            {
                void Write(ILogger log, Envelope envelope, List<Seen> all, Dictionary<string, Position> byDevice)
                {
                    log.LogDebug("{Envelope}", {|#0:envelope|});
                    log.LogDebug("{All}", {|#1:all|});
                    log.LogDebug("{ByDevice}", {|#2:byDevice|});
                    log.LogDebug("{Pair}", {|#3:(1, (2, envelope))|});
                }
            }
            """,
            Holder(0, "Envelope"),
            Holder(1, "List<Seen>"),
            Holder(2, "Dictionary<string, Position>"),
            Holder(3, "(int, (int, Envelope envelope))"));

    [Fact]
    public Task A_record_of_another_project_is_refused() =>
        VerifyMessages("""
            class C
            {
                string Text(
                    Ubisum.Kernel.Analyzers.Tests.CompiledRecord record,
                    Ubisum.Kernel.Analyzers.Tests.CompiledRecordStruct recordStruct) =>
                    $"{{|#0:record|}} {{|#1:recordStruct|}}";
            }
            """,
            Holder(0, "CompiledRecord"),
            Holder(1, "CompiledRecordStruct"));

    /// <summary>A derived record writes its base's parts too.</summary>
    [Fact]
    public Task A_message_in_a_base_record_is_refused() =>
        VerifyMessages("""
            record Parent(Position Position);

            record Child(int Times) : Parent(new Position());

            record Grandchild() : Child(0);

            class C
            {
                string Text(Grandchild seen) => $"{{|#0:seen|}}";
            }
            """,
            Holder(0, "Grandchild"));

    [Fact]
    public Task A_record_without_a_message_and_a_records_parts_pass() =>
        VerifyMessages("""
            record Seen(string DeviceId, Position Position);

            record Known(string DeviceId, RedactedMessage Position);

            class Holder
            {
                public Position? Position { get; set; }
            }

            class C
            {
                void Write(ILogger log, Seen seen, Known known, Holder holder)
                {
                    log.LogDebug("From {DeviceId}: {Position}", seen.DeviceId, seen.Position.ForLog());
                    log.LogDebug("{Known} {Pair}", known, (seen.DeviceId, seen.Position.ForLog()));
                    log.LogDebug("The class's name only: {Holder}", holder);
                }
            }
            """);

    /// <summary>The search of a type's parts ends, also in a generic type that holds ever new types of itself.</summary>
    [Fact]
    public Task A_type_that_holds_itself_passes() =>
        VerifyMessages("""
            record Node(int Value, Node? Next, List<Node> Children);

            record Growing<T>(T Value, Growing<List<T>>? Next);

            class C
            {
                string Text(Node node, Growing<int> growing) => $"{node} {growing}";
            }
            """);

    [Fact]
    public Task ForLog_and_a_messages_plain_fields_pass() =>
        VerifyMessages("""
            static partial class PositionLog
            {
                [LoggerMessage(Level = LogLevel.Warning, Message = "Rejected from {DeviceId}: {Position}")]
                static partial void RejectedWarn(this ILogger log, string deviceId, RedactedMessage position);

                static void Write(ILogger log, Position position)
                {
                    log.RejectedWarn(position.DeviceId, position.ForLog());
                    log.LogDebug("Position {Position}, {Count} cells", position.ForLog(), position.Cells.Count);
                    log.LogDebug("Cells {Cells}", position.Cells.Select(c => c.ForLog()));
                    _ = $"{position.ForLog()}" + position.ForLog() + position.ForLog().ToString() + nameof(position);
                }
            }
            """);

    [Fact]
    public Task A_message_that_is_not_made_a_text_passes() =>
        VerifyMessages("""
            class C
            {
                void Handle(Position position)
                {
                    Store(position);
                    _ = position.Equals(position);
                    _ = position == null;
                }

                void Store(object message) { }
            }
            """);

    /// <summary>What the analyzer cannot know: only the declared type is seen (Kernel spec 6.10 item 3).</summary>
    [Fact]
    public Task A_message_in_a_variable_of_type_object_is_not_found() =>
        VerifyMessages("""
            class C
            {
                void Write(ILogger log, Position position)
                {
                    object hidden = position;
                    log.LogDebug("Position {Position}", hidden);
                }
            }
            """);

    private static DiagnosticResult One(int location, string type) =>
        Error(location, type, _useForLog);

    private static DiagnosticResult List(int location, string type) =>
        Error(location, type, _logTheHolder);

    private static DiagnosticResult Holder(int location, string type) =>
        Error(location, type, _logTheParts);

    private static Task VerifyMessages(string code, params DiagnosticResult[] expected) =>
        Verify(_usings + code + _protocol, expected);
}
