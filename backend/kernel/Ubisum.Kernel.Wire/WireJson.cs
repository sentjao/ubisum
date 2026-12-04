using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.Json.Serialization.Metadata;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// The one JSON configuration (Kernel spec 6.2, 6.4): every JSON our code or our libraries write or read. The base is
/// System.Text.Json's <c>General</c> defaults; <see cref="Apply"/> sets every setting we rely on explicitly, because
/// some libraries start from <c>Web</c>. <c>new JsonSerializerOptions</c> is written only here.
/// </summary>
public static class WireJson
{
    /// <summary>The configuration for our own calls. Read-only.</summary>
    public static JsonSerializerOptions Options { get; } = CreateOptions();

    /// <summary>
    /// For the golden-sample tests only (6.2, HLD 14.9): <see cref="Options"/>, but reading case-sensitively and
    /// refusing a field the type does not know. Read-only.
    /// </summary>
    public static JsonSerializerOptions StrictForSamples { get; } = CreateStrictForSamples();

    /// <summary>Puts the configuration onto a library's own instance (6.4). Safe to call twice.</summary>
    /// <exception cref="InvalidOperationException"><paramref name="options"/> is already read-only.</exception>
    public static void Apply(JsonSerializerOptions options)
    {
        ArgumentNullException.ThrowIfNull(options);

        options.PropertyNamingPolicy = JsonNamingPolicy.CamelCase;
        options.DictionaryKeyPolicy = null;
        options.PropertyNameCaseInsensitive = true;
        options.NumberHandling = JsonNumberHandling.Strict;
        options.DefaultIgnoreCondition = JsonIgnoreCondition.Never;
        options.UnmappedMemberHandling = JsonUnmappedMemberHandling.Skip;
        options.RespectNullableAnnotations = false;
        options.RespectRequiredConstructorParameters = false;
        options.ReadCommentHandling = JsonCommentHandling.Disallow;
        options.AllowTrailingCommas = false;
        options.IncludeFields = false;
        options.Encoder = WireJsonEncoder.Instance;
        PutEnumConverterFirst(options.Converters);
    }

    /// <summary>First, so that a library's own enum converter in the same list never wins.</summary>
    private static void PutEnumConverterFirst(IList<JsonConverter> converters)
    {
        foreach (var ours in converters.OfType<TolerantEnumConverterFactory>().ToList())
        {
            converters.Remove(ours);
        }

        converters.Insert(0, new TolerantEnumConverterFactory());
    }

    private static JsonSerializerOptions CreateOptions()
    {
        var options = new JsonSerializerOptions(JsonSerializerDefaults.General)
        {
            TypeInfoResolver = new DefaultJsonTypeInfoResolver(),
        };
        Apply(options);
        options.MakeReadOnly();
        return options;
    }

    private static JsonSerializerOptions CreateStrictForSamples()
    {
        var options = new JsonSerializerOptions(Options)
        {
            PropertyNameCaseInsensitive = false,
            UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        };
        options.MakeReadOnly();
        return options;
    }
}
