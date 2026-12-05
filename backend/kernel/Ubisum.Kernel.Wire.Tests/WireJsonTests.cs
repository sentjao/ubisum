using System.Text.Json;
using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>The one JSON configuration (Kernel spec 6.2) and how it reaches a library's options (6.4).</summary>
public class WireJsonTests
{
    [Fact]
    public void Options_hold_every_setting_we_rely_on() => AssertWireSettings(WireJson.Options);

    [Fact]
    public void Options_are_read_only() => Assert.True(WireJson.Options.IsReadOnly);

    [Theory]
    [InlineData(JsonSerializerDefaults.General)]
    [InlineData(JsonSerializerDefaults.Web)]
    public void Apply_gives_a_library_s_options_every_setting(JsonSerializerDefaults defaults)
    {
#pragma warning disable UBI0001 // a library's own options, as a library makes them: what Apply is tested on (Kernel spec 6.4)
        var options = new JsonSerializerOptions(defaults);
#pragma warning restore UBI0001

        WireJson.Apply(options);

        AssertWireSettings(options);
    }

    [Fact]
    public void Apply_puts_the_enum_converter_before_a_library_s_own()
    {
#pragma warning disable UBI0001 // a library's own options, as a library makes them: what Apply is tested on (Kernel spec 6.4)
        var options = new JsonSerializerOptions { Converters = { new JsonStringEnumConverter() } };
#pragma warning restore UBI0001

        WireJson.Apply(options);

        Assert.Equal("\"unknown\"", JsonSerializer.Serialize(Reason.Unknown, options));
        Assert.Equal(Reason.Unknown, JsonSerializer.Deserialize<Reason>("\"burgled\"", options));
    }

    [Fact]
    public void Apply_twice_keeps_one_enum_converter()
    {
#pragma warning disable UBI0001 // a library's own options, as a library makes them: what Apply is tested on (Kernel spec 6.4)
        var options = new JsonSerializerOptions();
#pragma warning restore UBI0001

        WireJson.Apply(options);
        WireJson.Apply(options);

        Assert.Single(options.Converters);
    }

    [Fact]
    public void Apply_refuses_read_only_options() =>
        Assert.Throws<InvalidOperationException>(() => WireJson.Apply(WireJson.Options));

    [Fact]
    public void A_property_is_written_camelCase_and_a_null_is_written() =>
        Assert.Equal(
            """{"name":null,"reason":"stolen"}""",
            JsonSerializer.Serialize(new SampleNested { Reason = Reason.Stolen }, WireJson.Options));

    [Fact]
    public void An_unknown_field_is_ignored() =>
        Assert.Equal(
            new SampleNested { Name = "inner" },
            JsonSerializer.Deserialize<SampleNested>("""{"name":"inner","colour":"red"}""", WireJson.Options));

    [Fact]
    public void A_missing_field_reads_as_null() =>
        Assert.Equal(
            new SampleNested { Name = "inner" },
            JsonSerializer.Deserialize<SampleNested>("""{"name":"inner"}""", WireJson.Options));

    [Fact]
    public void Another_case_is_read() =>
        Assert.Equal(
            new SampleNested { Name = "inner", Reason = Reason.Stolen },
            JsonSerializer.Deserialize<SampleNested>("""{"NAME":"inner","Reason":"stolen"}""", WireJson.Options));

    [Fact]
    public void A_quoted_number_is_refused() =>
        Assert.Throws<JsonException>(() =>
            JsonSerializer.Deserialize<SampleMessage>("""{"count":"42"}""", WireJson.Options));

    [Fact]
    public void A_comment_and_a_trailing_comma_are_refused()
    {
        Assert.Throws<JsonException>(() =>
            JsonSerializer.Deserialize<SampleNested>("""{"name":"inner" /* c */}""", WireJson.Options));
        Assert.Throws<JsonException>(() =>
            JsonSerializer.Deserialize<SampleNested>("""{"name":"inner",}""", WireJson.Options));
    }

    [Fact]
    public void The_letters_of_every_language_are_written_as_they_are() =>
        Assert.Equal("\"Shalom, שלום, привет\"", Write("Shalom, שלום, привет"));

    [Fact]
    public void HTML_sensitive_characters_are_escaped() =>
        Assert.Equal("\"\\u003C/b\\u003E\\u0026\\u0027\\u002B\\u0060\"", Write("</b>&'+`"));

    [Fact]
    public void A_line_break_is_escaped() =>
        Assert.Equal("\"a\\nb\\rc\\u2028d\\u2029\"", Write($"a\nb\rc{(char)0x2028}d{(char)0x2029}"));

    [Theory]
    [InlineData(0x061C)]
    [InlineData(0x200E)]
    [InlineData(0x200F)]
    [InlineData(0x202A)]
    [InlineData(0x202B)]
    [InlineData(0x202C)]
    [InlineData(0x202D)]
    [InlineData(0x202E)]
    [InlineData(0x2066)]
    [InlineData(0x2067)]
    [InlineData(0x2068)]
    [InlineData(0x2069)]
    public void A_bidi_control_is_escaped(int codePoint) =>
        Assert.Equal($"\"rlo\\u{codePoint:X4}gnp.exe\"", Write($"rlo{(char)codePoint}gnp.exe"));

    [Fact]
    public void The_strict_options_refuse_an_unknown_field() =>
        Assert.Throws<JsonException>(() =>
            JsonSerializer.Deserialize<SampleNested>("""{"name":"inner","colour":"red"}""", WireJson.StrictForSamples));

    [Fact]
    public void The_strict_options_refuse_another_case() =>
        Assert.Throws<JsonException>(() =>
            JsonSerializer.Deserialize<SampleNested>("""{"Name":"inner"}""", WireJson.StrictForSamples));

    [Fact]
    public void The_strict_options_write_as_the_options_do()
    {
        var nested = new SampleNested { Name = "inner", Reason = Reason.FalseAlarm };

        Assert.True(WireJson.StrictForSamples.IsReadOnly);
        Assert.Equal(
            JsonSerializer.Serialize(nested, WireJson.Options),
            JsonSerializer.Serialize(nested, WireJson.StrictForSamples));
    }

    private static string Write(string value) => JsonSerializer.Serialize(value, WireJson.Options);

    private static void AssertWireSettings(JsonSerializerOptions options)
    {
        Assert.Same(JsonNamingPolicy.CamelCase, options.PropertyNamingPolicy);
        Assert.Null(options.DictionaryKeyPolicy);
        Assert.True(options.PropertyNameCaseInsensitive);
        Assert.Equal(JsonNumberHandling.Strict, options.NumberHandling);
        Assert.Equal(JsonIgnoreCondition.Never, options.DefaultIgnoreCondition);
        Assert.Equal(JsonUnmappedMemberHandling.Skip, options.UnmappedMemberHandling);
        Assert.False(options.RespectNullableAnnotations);
        Assert.False(options.RespectRequiredConstructorParameters);
        Assert.Equal(JsonCommentHandling.Disallow, options.ReadCommentHandling);
        Assert.False(options.AllowTrailingCommas);
        Assert.False(options.IncludeFields);
        Assert.Equal("ש\\u202E", options.Encoder?.Encode($"ש{(char)0x202E}"));
        Assert.Equal("TolerantEnumConverterFactory", options.Converters[0].GetType().Name);
    }
}
