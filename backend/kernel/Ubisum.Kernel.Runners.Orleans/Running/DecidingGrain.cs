using Orleans;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>
/// The base of a capability's grain which decides (Kernel spec 4.2; the author, 23.12): one entry method per input type,
/// a single line each, calling <see cref="Command{T}"/> or <see cref="Fact{T}"/> - so the method says the input's kind.
/// The stream is the grain's key. It keeps no state between inputs: every input loads its state from the database (4.3).
/// </summary>
/// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
/// <typeparam name="TState">The decider's state.</typeparam>
/// <typeparam name="TEvent">The stream's event type.</typeparam>
/// <param name="runner">The capability's runner steps, a singleton.</param>
/// <param name="decider">The stream's decider, a singleton.</param>
public abstract class DecidingGrain<TStore, TState, TEvent>(
    InputRunner<TStore> runner,
    IDecider<TState, TEvent> decider) : Grain
    where TStore : class, ICapabilityStore
    where TEvent : notnull
{
    /// <summary>Handles a command: it may be refused.</summary>
    /// <param name="input">The command, as the entry method received it.</param>
    /// <exception cref="TransientHandlingException">Not ended; the same input may be sent again.</exception>
    protected Task<HandlingResult> Command<T>(Message<T> input) =>
        runner.CommandAsync(decider, this.GetPrimaryKey(), input);

    /// <summary>Handles a fact: it is never refused.</summary>
    /// <param name="input">The fact, as the entry method received it.</param>
    /// <exception cref="TransientHandlingException">Not ended; the same input may be sent again.</exception>
    protected Task<HandlingResult> Fact<T>(Message<T> input) =>
        runner.FactAsync(decider, this.GetPrimaryKey(), input);
}
