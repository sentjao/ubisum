namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// UBI0003, a GUID's bytes only through <c>GuidBytesExtensions</c> (rule 6, Kernel spec 1.4 item 2, 2.9; the author,
/// 05.12: "Of course b").
/// </summary>
public class GuidBytesAnalyzerTests : AnalyzerTests<GuidBytesAnalyzer>
{
    [Fact]
    public Task Every_way_to_bytes_is_refused() =>
        Verify("""
            using System;

            class C
            {
                byte[] Plain(Guid id) => {|#0:id.ToByteArray()|};
                byte[] BigEndian(Guid id) => {|#1:id.ToByteArray(bigEndian: true)|};
                bool Write(Guid id, Span<byte> bytes) => {|#2:id.TryWriteBytes(bytes)|};
                bool WriteBigEndian(Guid id, Span<byte> bytes) => {|#3:id.TryWriteBytes(bytes, true, out _)|};
            }
            """,
            Error(0, "Guid.ToByteArray()"),
            Error(1, "Guid.ToByteArray(bool)"),
            Error(2, "Guid.TryWriteBytes(Span<byte>)"),
            Error(3, "Guid.TryWriteBytes(Span<byte>, bool, int)"));

    /// <summary>A LINQ callback in every form (the author, 05.12: "also if it's a callback in Linq").</summary>
    [Fact]
    public Task A_LINQ_callback_is_refused_in_every_form() =>
        Verify("""
            using System;
            using System.Collections.Generic;
            using System.Linq;

            class C
            {
                IEnumerable<byte[]> Lambda(IEnumerable<Guid> ids) => ids.Select(id => {|#0:id.ToByteArray()|});
                IEnumerable<byte[]> Query(IEnumerable<Guid> ids) => from id in ids select {|#1:id.ToByteArray()|};
                IQueryable<byte[]> Expression(IQueryable<Guid> ids) => ids.Select(id => {|#2:id.ToByteArray()|});
                IEnumerable<Guid> FromBytes(IEnumerable<byte[]> all) => all.Select(bytes => {|#3:new Guid(bytes)|});
                Func<byte[]> Delegate(Guid id) => {|#4:id.ToByteArray|};
            }
            """,
            Error(0, "Guid.ToByteArray()"),
            Error(1, "Guid.ToByteArray()"),
            Error(2, "Guid.ToByteArray()"),
            Error(3, "new Guid(byte[])"),
            Error(4, "Guid.ToByteArray()"));

    [Fact]
    public Task Every_way_from_bytes_is_refused() =>
        Verify("""
            using System;

            class C
            {
                Guid Array(byte[] bytes) => {|#0:new Guid(bytes)|};
                Guid Span(ReadOnlySpan<byte> bytes) => {|#1:new Guid(bytes)|};
                Guid BigEndian(ReadOnlySpan<byte> bytes) => {|#2:new Guid(bytes, bigEndian: true)|};
                Guid TargetTyped(byte[] bytes) => {|#3:new(bytes)|};
            }
            """,
            Error(0, "new Guid(byte[])"),
            Error(1, "new Guid(ReadOnlySpan<byte>)"),
            Error(2, "new Guid(ReadOnlySpan<byte>, bool)"),
            Error(3, "new Guid(byte[])"));

    [Fact]
    public Task A_GUID_s_text_and_fields_pass() =>
        Verify("""
            using System;

            class C
            {
                Guid Text(string text) => new Guid(text);
                Guid Utf8Text(ReadOnlySpan<byte> utf8) => Guid.Parse(utf8);
                Guid Fields() => new Guid(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
                string Format(Guid id) => id.ToString("D");
            }
            """);

    [Fact]
    public Task The_wire_s_home_is_not_checked() =>
        VerifyIn("Ubisum.Kernel.Wire", """
            using System;

            static class GuidBytesExtensions
            {
                public static byte[] ToBigEndianBytes(this Guid id) => id.ToByteArray(bigEndian: true);
                public static Guid ToBigEndianGuid(this ReadOnlySpan<byte> bytes) => new(bytes, bigEndian: true);
            }
            """);
}
