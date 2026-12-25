using System.Reflection;
using System.Text.Json.Serialization;

namespace Ubisum.Kernel;

/// <summary>
/// A decision's code — a refusal's or an "already so" (Kernel spec 4.1). The capability declares its codes as an
/// <c>enum</c>, each member with <c>[JsonStringEnumMemberName("…")]</c>; <see cref="Of{TCode}"/> wraps a member and
/// refuses one without the attribute, so a code reaches the wire only as its declared literal, never as the member's
/// name — a rename in the IDE never changes a code the app knows.
/// </summary>
public readonly record struct DecisionCode
{
    private DecisionCode(Type codes, string literal)
    {
        Codes = codes;
        Literal = literal;
    }

    /// <summary>What the wire carries: the member's <c>[JsonStringEnumMemberName]</c>.</summary>
    public string Literal { get; }

    /// <summary>The capability's code enum; two enums with the same literal are different codes.</summary>
    private Type Codes { get; }

    /// <summary>The code of an enum member that carries <c>[JsonStringEnumMemberName]</c>.</summary>
    public static DecisionCode Of<TCode>(TCode code) where TCode : struct, Enum => new(typeof(TCode), Literals<TCode>.Of(code));

    /// <summary>Whether this is the code of that member.</summary>
    public bool Is<TCode>(TCode code) where TCode : struct, Enum => this == Of(code);

    public override string ToString() => Literal;

    /// <summary>The literals of one code enum, read once.</summary>
    private static class Literals<TCode> where TCode : struct, Enum
    {
        private static readonly Dictionary<TCode, string?> _byMember = typeof(TCode)
            .GetFields(BindingFlags.Public | BindingFlags.Static)
            .ToDictionary(
                field => (TCode)field.GetValue(null)!,
                field => field.GetCustomAttribute<JsonStringEnumMemberNameAttribute>()?.Name);

        public static string Of(TCode code)
        {
            if (!_byMember.TryGetValue(code, out var literal))
                throw new ArgumentOutOfRangeException(nameof(code), code, $"Not a member of {typeof(TCode).Name}.");
            return !string.IsNullOrWhiteSpace(literal)
                ? literal
                : throw new ArgumentException(
                    $"{typeof(TCode).Name}.{code} has no [JsonStringEnumMemberName]: a decision's code is its declared literal (Kernel spec 4.1).",
                    nameof(code));
        }
    }
}
