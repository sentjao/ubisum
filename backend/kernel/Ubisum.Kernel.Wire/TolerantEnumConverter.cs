using System.Reflection;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// The Kernel's string-enum converter for every enum (Kernel spec 6.2, "The converter's details"): written camelCase,
/// read in any case, a number refused, and an unknown name read as <c>Unknown</c> when the enum's member 0 is
/// <c>Unknown</c> — otherwise refused. A <c>[Flags]</c> enum is refused at its first use.
/// </summary>
internal sealed class TolerantEnumConverterFactory : JsonConverterFactory
{
    public override bool CanConvert(Type typeToConvert) => typeToConvert.IsEnum;

    public override JsonConverter CreateConverter(Type typeToConvert, JsonSerializerOptions options) =>
        typeToConvert.IsDefined(typeof(FlagsAttribute), inherit: false)
            ? throw new NotSupportedException(
                $"{typeToConvert} is a [Flags] enum: on the wire a set is a list of values (Kernel spec 6.2).")
            : (JsonConverter)Activator.CreateInstance(
                typeof(TolerantEnumConverter<>).MakeGenericType(typeToConvert),
                ConstructorWithItsOwnExceptions, binder: null, args: null, culture: null)!;

    /// <summary>The converter's own error (a clash of names) reaches the caller as it is, not wrapped by reflection.</summary>
    private const BindingFlags ConstructorWithItsOwnExceptions =
        BindingFlags.Public | BindingFlags.Instance | BindingFlags.DoNotWrapExceptions;
}

/// <summary>One enum's converter: its JSON names, both ways, taken once from the enum's declaration.</summary>
internal sealed class TolerantEnumConverter<T> : JsonConverter<T>
    where T : struct, Enum
{
    private readonly Dictionary<string, T> _valuesByName = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<T, string> _namesByValue = [];
    private readonly bool _readsUnknownNames;

    public TolerantEnumConverter()
    {
        foreach (var member in typeof(T).GetFields(BindingFlags.Public | BindingFlags.Static))
        {
            Add(JsonName(member), (T)member.GetValue(null)!);
        }

        _readsUnknownNames = HasUnknownAtZero();
    }

    public override T Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options) =>
        reader.TokenType == JsonTokenType.String
            ? ValueOf(reader.GetString()!)
            : throw new JsonException($"{typeof(T)} is read from a string; a number is refused (Kernel spec 6.2).");

    public override void Write(Utf8JsonWriter writer, T value, JsonSerializerOptions options) =>
        writer.WriteStringValue(NameOf(value));

    public override T ReadAsPropertyName(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options) =>
        ValueOf(reader.GetString()!);

    public override void WriteAsPropertyName(Utf8JsonWriter writer, T value, JsonSerializerOptions options) =>
        writer.WritePropertyName(NameOf(value));

    private static string JsonName(FieldInfo member) =>
        member.GetCustomAttribute<JsonStringEnumMemberNameAttribute>()?.Name
        ?? JsonNamingPolicy.CamelCase.ConvertName(member.Name);

    private void Add(string name, T value)
    {
        if (!_valuesByName.TryAdd(name, value))
        {
            throw new NotSupportedException(
                $"{typeof(T)} has two members named \"{name}\" in JSON, which is read in any case (Kernel spec 6.2).");
        }

        _namesByValue.TryAdd(value, name);
    }

    private static bool HasUnknownAtZero() =>
        typeof(T).GetField("Unknown", BindingFlags.Public | BindingFlags.Static)?.GetValue(null) is T unknown
        && EqualityComparer<T>.Default.Equals(unknown, default);

    private T ValueOf(string name) =>
        _valuesByName.TryGetValue(name, out var value) ? value
        : _readsUnknownNames ? default
        : throw new JsonException($"\"{name}\" is not a member of {typeof(T)}, which has no Unknown = 0.");

    private string NameOf(T value) =>
        _namesByValue.TryGetValue(value, out var name)
            ? name
            : throw new JsonException($"{value} is not a declared member of {typeof(T)}; it is never written.");
}
