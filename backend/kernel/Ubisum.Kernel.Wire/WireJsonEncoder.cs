using System.Text.Encodings.Web;
using System.Text.Unicode;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// The encoder of the one JSON configuration (Kernel spec 6.2): the letters of every language are written as they
/// are, so raw JSON stays readable in logs and dead letters; HTML-sensitive and control characters stay escaped, as by
/// the default; and the bidi controls are escaped too, so raw JSON is never shown in a spoofed order.
/// </summary>
internal static class WireJsonEncoder
{
    /// <summary>The characters that reorder the text around them ("Trojan Source"): ALM, LRM, RLM, LRE … RLO, LRI … PDI.</summary>
    public static IReadOnlyList<char> BidiControls { get; } =
    [
        '؜',
        '‎', '‏',
        '‪', '‫', '‬', '‭', '‮',
        '⁦', '⁧', '⁨', '⁩',
    ];

    public static JavaScriptEncoder Instance { get; } = Create();

    private static JavaScriptEncoder Create()
    {
        var settings = new TextEncoderSettings(UnicodeRanges.All);
        settings.ForbidCharacters([.. BidiControls]);
        return JavaScriptEncoder.Create(settings);
    }
}
