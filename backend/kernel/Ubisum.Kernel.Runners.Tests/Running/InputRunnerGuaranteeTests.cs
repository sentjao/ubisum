using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The guarantee kit (Kernel spec 4.4) against the bare runner steps, on PostgreSQL 18.</summary>
public sealed class InputRunnerGuaranteeTests(CounterDatabase database)
    : GuaranteeTests<ICounterStore>, IAsyncDisposable
{
    private readonly ServiceProvider _services =
        database.Services(new ServiceCollection().AddLogging());

    protected override IServiceProvider Services => _services;

    private InputRunner<ICounterStore> Runner => _services.GetRequiredService<InputRunner<ICounterStore>>();

    public ValueTask DisposeAsync() => _services.DisposeAsync();

    protected override Task<HandlingResult> CommandAsync(Guid counterId, Message<RaiseCounter> input) =>
        Runner.CommandAsync(Decider, counterId, input);

    protected override Task<HandlingResult> FactAsync(Guid counterId, Message<Counted> input) =>
        Runner.FactAsync(Decider, counterId, input);
}
