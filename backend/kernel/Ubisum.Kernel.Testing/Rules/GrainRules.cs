using System.Reflection;
using Orleans;

namespace Ubisum.Kernel.Testing;

/// <summary>
/// The architecture rules of a grain's signature, by reflection (Kernel spec 7.4; the author, 23.12). A test calls it in
/// one line: <c>GrainRules.Check(typeof(IIncidentGrain).Assembly)</c>.
/// </summary>
public static class GrainRules
{
    /// <summary>
    /// Every method of every grain interface in the assembly takes exactly one <see cref="Message{T}"/> with a concrete
    /// <c>T</c> (Kernel spec 1.11, rule 5). The interfaces are searched in the assembly, as Orleans finds them, and not
    /// taken from our registrations (7.3). An assembly without a grain method fails too: it is the wrong one.
    /// </summary>
    /// <param name="assembly">The assembly with the grain interfaces.</param>
    public static void Check(Assembly assembly)
    {
        var methods = GrainMethodsIn(assembly).ToList();
        Assert.True(
            methods.Count > 0,
            $"No grain method in {assembly.GetName().Name}. Is it the right assembly?");

        var wrong = methods
            .Where(method => !TakesOneMessage(method))
            .Select(method => $"{method.DeclaringType!.Name}.{method.Name}")
            .ToList();
        Assert.True(
            wrong.Count == 0,
            "A grain method takes exactly one Message<T> with a concrete T (Kernel spec 1.11, rule 5). "
            + "Put any other value into the message's body. Wrong: " + string.Join(", ", wrong));
    }

    // GetMethods() of an interface leaves out the methods of its ancestors, so they are asked too.
    private static IEnumerable<MethodInfo> GrainMethodsIn(Assembly assembly) =>
        assembly.GetTypes()
            .Where(type => type.IsInterface && typeof(IGrain).IsAssignableFrom(type))
            .SelectMany(type => type.GetInterfaces().Append(type))
            .SelectMany(type => type.GetMethods())
            .Distinct();

    private static bool TakesOneMessage(MethodInfo method)
    {
        var parameters = method.GetParameters();
        if (parameters.Length != 1)
        {
            return false;
        }

        var type = parameters[0].ParameterType;
        return type.IsGenericType
            && type.GetGenericTypeDefinition() == typeof(Message<>)
            && !type.ContainsGenericParameters;
    }
}
