using System.Reflection;
using Orleans;
using Xunit.Sdk;

namespace Ubisum.Kernel.Testing.Tests;

/// <summary>
/// The rule of a grain method's one message (Kernel spec 1.11, rule 5): what passes, and each wrong form caught by name.
/// </summary>
public sealed class GrainRulesTests
{
    [Fact]
    public void One_message_with_a_concrete_body_passes() => GrainRules.Check(new AssemblyOf(typeof(IGoodGrain)));

    [Theory]
    [InlineData(typeof(ISecondParameterGrain), "ISecondParameterGrain.RaiseAsync")]
    [InlineData(typeof(ICancellableGrain), "ICancellableGrain.RaiseAsync")]
    [InlineData(typeof(IBareBodyGrain), "IBareBodyGrain.RaiseAsync")]
    [InlineData(typeof(IBaseMessageGrain), "IBaseMessageGrain.RaiseAsync")]
    [InlineData(typeof(IGenericMethodGrain), "IGenericMethodGrain.RaiseAsync")]
    [InlineData(typeof(INoParameterGrain), "INoParameterGrain.RaiseAsync")]
    [InlineData(typeof(IInheritingGrain), "ILockable.LockAsync")]
    public void A_wrong_method_is_named(Type grain, string wrong) =>
        Assert.EndsWith("Wrong: " + wrong, FailureOf(new AssemblyOf(typeof(IGoodGrain), grain)));

    [Fact]
    public void Every_wrong_method_is_named_once() =>
        Assert.EndsWith(
            "Wrong: ILockable.LockAsync, IBareBodyGrain.RaiseAsync",
            FailureOf(new AssemblyOf(typeof(IInheritingGrain), typeof(IOtherInheritingGrain), typeof(IBareBodyGrain))));

    [Fact]
    public void An_assembly_without_a_grain_fails() =>
        Assert.Contains("No grain method in Ubisum.Kernel.Testing.", FailureOf(typeof(GrainRules).Assembly));

    [Fact]
    public void An_interface_which_is_not_a_grain_is_not_checked() =>
        Assert.Contains("No grain method", FailureOf(new AssemblyOf(typeof(ILockable))));

    private static string FailureOf(Assembly assembly) =>
        Assert.ThrowsAny<XunitException>(() => GrainRules.Check(assembly)).Message;

    /// <summary>An assembly of the given types alone, so that each wrong form is checked apart.</summary>
    private sealed class AssemblyOf(params Type[] types) : Assembly
    {
        public override Type[] GetTypes() => types;

        public override AssemblyName GetName() => new("Grains");
    }

    internal interface IGoodGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync(Message<RaiseCounter> input);

        Task<HandlingResult> CountAsync(Message<Counted> input);
    }

    internal interface ISecondParameterGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync(Message<RaiseCounter> input, int attempt);
    }

    internal interface ICancellableGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync(Message<RaiseCounter> input, CancellationToken cancellationToken);
    }

    internal interface IBareBodyGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync(RaiseCounter input);
    }

    internal interface IBaseMessageGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync(Message input);
    }

    internal interface IGenericMethodGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync<T>(Message<T> input);
    }

    internal interface INoParameterGrain : IGrainWithGuidKey
    {
        Task<HandlingResult> RaiseAsync();
    }

    internal interface ILockable
    {
        Task<HandlingResult> LockAsync(Guid by);
    }

    internal interface IInheritingGrain : IGrainWithGuidKey, ILockable
    {
        Task<HandlingResult> RaiseAsync(Message<RaiseCounter> input);
    }

    internal interface IOtherInheritingGrain : IGrainWithGuidKey, ILockable;
}
