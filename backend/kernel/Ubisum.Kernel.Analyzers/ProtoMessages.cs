using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// What UBI0006 takes for a protobuf message (Kernel spec 6.10 item 3): a type that implements <c>IMessage</c>, and a
/// list of such a type, since a list's text is its items' full JSON.
/// </summary>
internal sealed class ProtoMessages(INamedTypeSymbol message)
{
    public bool Is(ITypeSymbol? type) =>
        type is not null && (IsOne(type) || IsList(type));

    /// <summary>A generated class, <c>IMessage</c> itself, or a type parameter bound to one of them.</summary>
    public bool IsOne(ITypeSymbol type) =>
        type is ITypeParameterSymbol parameter
            ? parameter.ConstraintTypes.Any(Implements)
            : Implements(type);

    /// <summary>
    /// The messages in a value, by the types the compiler knows: the value itself, or what stands under a conversion to
    /// <c>object</c>, in a branch of <c>?:</c>, <c>??</c> or <c>switch</c>, or among the arguments given as an array.
    /// </summary>
    public IEnumerable<IOperation> In(IOperation? value) =>
        value is null ? []
        : Is(value.Type) ? [AsWritten(value)]
        : PartsOf(value).SelectMany(In);

    private static IEnumerable<IOperation> PartsOf(IOperation value) =>
        value switch
        {
            IConversionOperation { OperatorMethod: null } conversion => [conversion.Operand],
            IConditionalOperation { WhenFalse: { } whenFalse } choice => [choice.WhenTrue, whenFalse],
            ICoalesceOperation choice => [choice.Value, choice.WhenNull],
            ISwitchExpressionOperation choice => choice.Arms.Select(a => a.Value),
            IArrayCreationOperation { Initializer: { } items } => items.ElementValues,
            ICollectionExpressionOperation items => items.Elements,
            _ => [],
        };

    /// <summary>The value with the type it has in the code: <c>RepeatedField&lt;Cell&gt;</c>, not the parameter's <c>IEnumerable&lt;Cell&gt;</c>.</summary>
    private static IOperation AsWritten(IOperation value) =>
        value is IConversionOperation { IsImplicit: true, Operand.Type: not null } conversion
            ? AsWritten(conversion.Operand)
            : value;

    private bool IsList(ITypeSymbol type) =>
        IsListItself(type) || type.AllInterfaces.Any(IsListItself);

    private bool IsListItself(ITypeSymbol type) =>
        type.OriginalDefinition.SpecialType == SpecialType.System_Collections_Generic_IEnumerable_T
        && IsOne(((INamedTypeSymbol)type).TypeArguments[0]);

    private bool Implements(ITypeSymbol type) =>
        SymbolEqualityComparer.Default.Equals(type, message)
        || type.AllInterfaces.Contains(message, SymbolEqualityComparer.Default);
}
