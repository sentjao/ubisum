using System.Collections.Concurrent;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>
/// The kit makes a decider per test and reads its calls, while all the tests share one silo: here a grain finds the
/// decider of its own test, by its key. A capability's decider is a plain singleton and needs none of this.
/// </summary>
public sealed class CounterDeciders
{
    private readonly ConcurrentDictionary<Guid, CounterDecider> _byCounter = new();

    public void Use(Guid counterId, CounterDecider decider) => _byCounter[counterId] = decider;

    public CounterDecider Of(Guid counterId) => _byCounter[counterId];
}
