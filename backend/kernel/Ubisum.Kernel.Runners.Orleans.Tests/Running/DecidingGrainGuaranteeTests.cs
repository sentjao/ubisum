using Microsoft.Extensions.DependencyInjection;
using Orleans;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>The guarantee kit (Kernel spec 4.4) against a real grain: each input is a call through a silo.</summary>
public sealed class DecidingGrainGuaranteeTests(CounterSilo silo) : GuaranteeTests<ICounterStore>, IClassFixture<CounterSilo>
{
    protected override IServiceProvider Services => silo.Services;

    protected override Task<HandlingResult> CommandAsync(Guid counterId, Message<RaiseCounter> input) =>
        GrainOf(counterId).RaiseAsync(input);

    protected override Task<HandlingResult> FactAsync(Guid counterId, Message<Counted> input) =>
        GrainOf(counterId).CountAsync(input);

    private ICounterGrain GrainOf(Guid counterId)
    {
        Services.GetRequiredService<CounterDeciders>().Use(counterId, Decider);
        return Services.GetRequiredService<IGrainFactory>().GetGrain<ICounterGrain>(counterId);
    }
}
