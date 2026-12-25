using System.Reflection;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// Makes a <see cref="TolerantEnumConverter{T}"/> for every enum (Kernel spec 6.2). A <c>[Flags]</c> enum is refused
/// at its first use: on the wire a set is a list of values.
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
                _constructorWithItsOwnExceptions, binder: null, args: null, culture: null)!;

    /// <summary>The converter's own error (a clash of names) reaches the caller as it is, not wrapped by reflection.</summary>
    private const BindingFlags _constructorWithItsOwnExceptions =
        BindingFlags.Public | BindingFlags.Instance | BindingFlags.DoNotWrapExceptions;
}
