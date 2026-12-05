namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>
/// UBI0002, a <c>ubi-*</c> name only through <c>UbiHeaders</c> (rule 6, Kernel spec 1.4 item 2; the author, 05.12:
/// "Case insensitive comparison of course").
/// </summary>
public class UbiNameAnalyzerTests : AnalyzerTests<UbiNameAnalyzer>
{
    [Fact]
    public Task A_ubi_literal_is_refused_in_every_form() =>
        Verify(""""
            class C
            {
                string Plain() => {|#0:"ubi-actor"|};
                string Verbatim() => {|#1:@"ubi-actor"|};
                string Raw() => {|#2:"""ubi-actor"""|};
                System.ReadOnlySpan<byte> Utf8() => {|#3:"ubi-actor"u8|};
                const string Prefix = {|#4:"ubi-"|};
                string Escaped() => {|#5:"\u0075bi-actor"|};
            }
            """",
            Error(0, "ubi-actor"),
            Error(1, "ubi-actor"),
            Error(2, "ubi-actor"),
            Error(3, "ubi-actor"),
            Error(4, "ubi-"),
            Error(5, "ubi-actor"));

    [Fact]
    public Task Any_case_is_refused() =>
        Verify("""
            class C
            {
                string Upper() => {|#0:"UBI-ACTOR"|};
                string Mixed() => {|#1:"Ubi-Actor"|};
            }
            """,
            Error(0, "UBI-ACTOR"),
            Error(1, "Ubi-Actor"));

    [Fact]
    public Task An_interpolated_string_starting_with_ubi_is_refused() =>
        Verify(""""
            class C
            {
                string Interpolated(string name) => {|#0:$"ubi-{name}"|};
                string RawInterpolated(string name) => {|#1:$"""ubi-{name}"""|};
            }
            """",
            Error(0, "ubi-"),
            Error(1, "ubi-"));

    [Fact]
    public Task An_attribute_s_argument_is_refused() =>
        Verify("""
            [System.AttributeUsage(System.AttributeTargets.Parameter)]
            class FromHeaderAttribute(string name) : System.Attribute;

            class C
            {
                void Handle([FromHeader({|#0:"ubi-actor"|})] string actor) { }
            }
            """,
            Error(0, "ubi-actor"));

    [Fact]
    public Task Other_text_passes() =>
        Verify("""
            class C
            {
                string NotAtTheStart() => "x-ubi-actor";
                string Underscore() => "ubi_actor";
                string Interpolated(string name) => $"{name}ubi-";
                string Concatenated() => "ub" + "i-actor";
            }
            """);

    [Fact]
    public Task The_wire_s_home_is_not_checked() =>
        VerifyIn("Ubisum.Kernel.Wire", """
            class C
            {
                const string Actor = "ubi-actor";
            }
            """);
}
