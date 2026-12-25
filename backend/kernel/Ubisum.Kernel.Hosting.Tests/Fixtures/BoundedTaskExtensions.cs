namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>A wait that fails after 30 s instead of hanging the run when what it waits for never comes.</summary>
internal static class BoundedTaskExtensions
{
    private static readonly TimeSpan _patience = TimeSpan.FromSeconds(30);

    public static Task Bounded(this Task task) => task.WaitAsync(_patience, TestContext.Current.CancellationToken);
}
