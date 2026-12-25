namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// UBI0004, <c>MessageId.FromStorage</c> only in the Kernel (rule 6, Kernel spec 1.4 item 2, 2.4; the author, 05.12:
/// "FromStorage ok"). The code is compiled against the real <c>Ubisum.Kernel.Wire</c>.
/// </summary>
public class FromStorageAnalyzerTests : AnalyzerTests<FromStorageAnalyzer>
{
    private const string _code = """
        using System;
        using Ubisum.Kernel.Wire;

        class C
        {
            MessageId Read(Guid stored) => {|#0:MessageId.FromStorage(stored)|};
        }
        """;

    [Fact]
    public Task A_host_is_refused() =>
        Verify(_code, Error(0));

    [Fact]
    public Task A_contract_is_refused() =>
        VerifyIn("Ubisum.DeviceConnectivity.Contracts", _code, Error(0));

    /// <summary>A LINQ callback in every form (the author, 05.12: "also if it's a callback in Linq").</summary>
    [Fact]
    public Task A_LINQ_callback_is_refused_in_every_form() =>
        Verify("""
            using System;
            using System.Collections.Generic;
            using System.Linq;
            using Ubisum.Kernel.Wire;

            class C
            {
                IEnumerable<MessageId> Group(IEnumerable<Guid> stored) => stored.Select({|#0:MessageId.FromStorage|});
                IEnumerable<MessageId> Lambda(IEnumerable<Guid> stored) => stored.Select(g => {|#1:MessageId.FromStorage(g)|});
                IEnumerable<MessageId> Query(IEnumerable<Guid> stored) => from g in stored select {|#2:MessageId.FromStorage(g)|};
                IQueryable<MessageId> Expression(IQueryable<Guid> stored) => stored.Select(g => {|#3:MessageId.FromStorage(g)|});
                Func<Guid, MessageId> Delegate() => {|#4:MessageId.FromStorage|};
            }
            """,
            Error(0),
            Error(1),
            Error(2),
            Error(3),
            Error(4));

    [Theory]
    [InlineData("Ubisum.Kernel.Wire")]
    [InlineData("Ubisum.Kernel.Orleans")]
    [InlineData("Ubisum.Kernel.Wire.Tests")]
    public Task A_Kernel_assembly_passes(string assembly) =>
        VerifyIn(assembly, _code.Replace("{|#0:", "").Replace("|}", ""));

    [Fact]
    public Task Computing_or_parsing_an_Id_passes() =>
        Verify("""
            using System;
            using Ubisum.Kernel.Wire;

            class C
            {
                MessageId Computed(Guid deviceId) => Ids.DeviceBatch(deviceId, 1);
                bool Parsed(string text, out MessageId? id) => MessageId.TryParse(text, out id);
            }
            """);
}
