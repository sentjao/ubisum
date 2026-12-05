using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Operations;

namespace Ubisum.Kernel.Analyzers;

/// <summary>The method an operation names, called or not.</summary>
internal static class MethodOperations
{
    /// <summary>A call <c>MessageId.FromStorage(g)</c>, or a method group <c>stored.Select(MessageId.FromStorage)</c>.</summary>
    public static IMethodSymbol MethodOf(IOperation operation) =>
        operation is IMethodReferenceOperation reference
            ? reference.Method
            : ((IInvocationOperation)operation).TargetMethod;
}
