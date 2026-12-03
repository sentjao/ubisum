using System.Reflection;
using Ubisum.Kernel.Annotations;

namespace Ubisum.Kernel.Annotations.Tests;

/// <summary>Where each annotation may stand (Kernel spec 6.11): a wider target would let it mark what no test reads.</summary>
public class AttributeUsageTests
{
    [Theory]
    [InlineData(typeof(CodeAttribute), AttributeTargets.Property)]
    [InlineData(typeof(PersonalDataAttribute), AttributeTargets.Property)]
    [InlineData(typeof(DeprecatedAttribute),
        AttributeTargets.Property | AttributeTargets.Class | AttributeTargets.Field | AttributeTargets.Method)]
    public void An_annotation_stands_only_where_the_spec_allows(Type annotation, AttributeTargets targets) =>
        Assert.Equal(targets, annotation.GetCustomAttribute<AttributeUsageAttribute>()!.ValidOn);
}
