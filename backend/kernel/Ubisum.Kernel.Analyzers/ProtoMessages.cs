using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// The types whose text shows a protobuf message whole, for UBI0006 (Kernel spec 6.10 item 3): a type that implements
/// <c>IMessage</c>, a list of messages, and a type whose <c>ToString()</c> writes its members, a message among them - a
/// record, a tuple, an anonymous object.
/// </summary>
internal sealed class ProtoMessages(INamedTypeSymbol message)
{
    /// <summary>Far above any real type; it ends the search in a generic type that holds ever new types of itself.</summary>
    private const int _mostTypes = 1000;

    public bool Is(ITypeSymbol? type) =>
        type is not null && TypesInTextOf(type).Any(Implements);

    /// <summary>A generated class, <c>IMessage</c> itself, or a type parameter bound to one of them.</summary>
    public bool IsOne(ITypeSymbol type) =>
        Implements(type) || BoundsOf(type).Any(Implements);

    public bool IsList(ITypeSymbol type) =>
        ItemsOf(type).Any(IsOne);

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

    /// <summary>The type and every type whose value stands in its text, at any depth, each once: a type may hold itself.</summary>
    private static IReadOnlyCollection<ITypeSymbol> TypesInTextOf(ITypeSymbol type)
    {
        var found = new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default) { type };
        var toLookInto = new Queue<ITypeSymbol>(found);
        while (toLookInto.Count > 0 && found.Count < _mostTypes)
        {
            var next = toLookInto.Dequeue();
            var parts = BoundsOf(next).Concat(ItemsOf(next)).Concat(MembersOf(next));
            foreach (var part in parts)
            {
                if (found.Add(part))
                {
                    toLookInto.Enqueue(part);
                }
            }
        }

        return found;
    }

    private static IEnumerable<ITypeSymbol> BoundsOf(ITypeSymbol type) =>
        type is ITypeParameterSymbol parameter ? parameter.ConstraintTypes : [];

    /// <summary>What a list holds: a log line writes a list's items one after another, each by its <c>ToString()</c>.</summary>
    private static IEnumerable<ITypeSymbol> ItemsOf(ITypeSymbol type) =>
        type.AllInterfaces
            .Prepend(type)
            .OfType<INamedTypeSymbol>()
            .Where(i => i.OriginalDefinition.SpecialType == SpecialType.System_Collections_Generic_IEnumerable_T)
            .Select(i => i.TypeArguments[0]);

    private static IEnumerable<ITypeSymbol> MembersOf(ITypeSymbol type) =>
        WritesItsMembers(type)
            ? type.GetMembers()
                .Where(m => m is { IsStatic: false, DeclaredAccessibility: Accessibility.Public })
                .Select(TypeOf)
                .OfType<ITypeSymbol>()
                .Concat(type.BaseType is { } parent ? MembersOf(parent) : [])
            : [];

    /// <summary>
    /// A record, a tuple, an anonymous object, a dictionary's pair, a nullable struct. A <c>ToString()</c> that a record
    /// writes by hand is not looked into: such a record is refused too.
    /// </summary>
    private static bool WritesItsMembers(ITypeSymbol type) =>
        type.IsRecord
        || IsCompiledRecordStruct(type)
        || type.IsTupleType
        || type.IsAnonymousType
        || type.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T
        || type.MetadataName == "KeyValuePair`2";

    /// <summary>
    /// A <c>record struct</c> of another project: Roslyn's <c>IsRecord</c> is false for it, as nothing in the compiled
    /// type says so but the <c>==</c> that the compiler wrote, which an ordinary struct does not get.
    /// </summary>
    private static bool IsCompiledRecordStruct(ITypeSymbol type) =>
        type.IsValueType
        && type.GetMembers(WellKnownMemberNames.EqualityOperatorName)
            .SelectMany(equality => equality.GetAttributes())
            .Any(a => a.AttributeClass?.Name == "CompilerGeneratedAttribute");

    private static ITypeSymbol? TypeOf(ISymbol member) =>
        member switch
        {
            IPropertySymbol property => property.Type,
            IFieldSymbol field => field.Type,
            _ => null,
        };

    private bool Implements(ITypeSymbol type) =>
        SymbolEqualityComparer.Default.Equals(type, message)
        || type.AllInterfaces.Contains(message, SymbolEqualityComparer.Default);
}
