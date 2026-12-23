using Orleans;
using Orleans.Runtime;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>The capability the test grain belongs to.</summary>
public interface ICounterStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "counter-one";
}

/// <summary>The kit's counter behind a grain; the key is the counter.</summary>
public interface ICounterGrain : IGrainWithGuidKey
{
    Task<HandlingResult> RaiseAsync(Message<RaiseCounter> input);

    Task<HandlingResult> CountAsync(Message<Counted> input);
}

/// <summary>A grain as a capability writes it, but for where its decider comes from (<see cref="CounterDeciders"/>).</summary>
public sealed class CounterGrain(InputRunner<ICounterStore> runner, CounterDeciders deciders, IGrainContext context)
    : DecidingGrain<ICounterStore, int, CounterMoved>(runner, deciders.Of(context.GrainId.GetGuidKey())), ICounterGrain
{
    public Task<HandlingResult> RaiseAsync(Message<RaiseCounter> input) => Command(input);

    public Task<HandlingResult> CountAsync(Message<Counted> input) => Fact(input);
}
