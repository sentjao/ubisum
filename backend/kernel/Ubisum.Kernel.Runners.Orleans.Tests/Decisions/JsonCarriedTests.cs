using System.Reflection;
using System.Reflection.Emit;
using Ubisum.Kernel.Wire;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>What is carried as JSON, and nothing else (Kernel spec 2.8 path 2).</summary>
public sealed class JsonCarriedTests
{
    [Fact]
    public void A_body_is_a_contract() => Assert.True(JsonCarried.IsContract(typeof(DoorReported)));

    [Theory]
    [InlineData("Ubisum.Incident.Contracts", true)]
    [InlineData("Ubisum.Kernel.Contracts", false)]
    [InlineData("Ubisum.Incident.Contracts.Upcasting", false)]
    [InlineData("Ubisum.Incident", false)]
    [InlineData("Another.Ubisum.Incident.Contracts", false)]
    public void Only_a_capability_s_contracts_assembly_holds_bodies(string assembly, bool expected) =>
        Assert.Equal(expected, JsonCarried.IsContract(TypeIn(assembly)));

    [Theory]
    [InlineData(typeof(HandlingResult))]
    [InlineData(typeof(HandlingResult.Rejected))]
    public void The_answer_is_a_handling_result(Type type) => Assert.True(JsonCarried.IsHandlingResult(type));

    [Theory]
    [InlineData(typeof(Message<DoorReported>))]
    [InlineData(typeof(MessageId))]
    [InlineData(typeof(NotAContract))]
    [InlineData(typeof(string))]
    public void Any_other_type_is_neither(Type type)
    {
        Assert.False(JsonCarried.IsContract(type));
        Assert.False(JsonCarried.IsHandlingResult(type));
    }

    private static Type TypeIn(string assembly) =>
        AssemblyBuilder.DefineDynamicAssembly(new AssemblyName(assembly), AssemblyBuilderAccess.Run)
            .DefineDynamicModule(assembly)
            .DefineType("AType")
            .CreateType();
}
