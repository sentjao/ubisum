using System.Collections.Concurrent;

namespace Ubisum.Spike.Wolverine;

/// <summary>One handling: which process handled which message, at which attempt, when (the test's clock).</summary>
public sealed record Handling(string Node, int Number, DateTimeOffset At, int Attempt = 0);

/// <summary>
/// What the spike's handlers did, shared by every host of a scenario: each handling and each start of a slow one, and
/// a way to wait for them.
/// </summary>
public sealed class HandledLog(string node, TimeProvider time)
{
    private readonly ConcurrentQueue<Handling> _handled = new();
    private readonly ConcurrentQueue<Handling> _started = new();

    public IReadOnlyList<Handling> Handled => [.. _handled];

    public IReadOnlyList<Handling> StartedSlow => [.. _started];

    public void Record(int number, int attempt) => _handled.Enqueue(new Handling(node, number, time.GetUtcNow(), attempt));

    public void Started(int number) => _started.Enqueue(new Handling(node, number, time.GetUtcNow()));
}

/// <summary>Holds every slow handler until the scenario releases them.</summary>
public sealed class SlowHandling
{
    private readonly TaskCompletionSource _released = new(TaskCreationOptions.RunContinuationsAsynchronously);

    public Task Released => _released.Task;

    public void Release() => _released.TrySetResult();
}
