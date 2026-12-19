namespace Ubisum.Kernel.Lease.Tests;

/// <summary>Post-lease steps that only count their runs.</summary>
internal sealed class CountingSteps : IExclusiveMigrationSteps
{
    private int _runs;

    public int Runs => _runs;

    public Task RunAsync(CancellationToken cancellationToken)
    {
        Interlocked.Increment(ref _runs);
        return Task.CompletedTask;
    }
}

/// <summary>Post-lease steps that run until cancelled — the lease lost or the stop — and say when they began.</summary>
internal sealed class EndlessSteps : IExclusiveMigrationSteps
{
    private readonly TaskCompletionSource _began = new(TaskCreationOptions.RunContinuationsAsynchronously);

    public Task Began => _began.Task;

    public async Task RunAsync(CancellationToken cancellationToken)
    {
        _began.TrySetResult();
        await Task.Delay(Timeout.Infinite, cancellationToken);
    }
}
