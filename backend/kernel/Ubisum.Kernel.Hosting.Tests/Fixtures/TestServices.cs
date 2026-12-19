using Microsoft.Extensions.Hosting;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>Three generations' stamps (KERNEL_GENERATION, <c>yyyyMMddTHHmmssfffffffZ</c>) in their order.</summary>
internal static class Stamps
{
    public static readonly GenerationStamp Older = GenerationStamp.Parse("20261215T0700000000000Z");
    public static readonly GenerationStamp Own = GenerationStamp.Parse("20261216T0700000000000Z");
    public static readonly GenerationStamp Newer = GenerationStamp.Parse("20261217T0700000000000Z");
}

/// <summary>
/// A plain service, as Orleans' or Wolverine's, registered above <c>AddCapability</c>: whether its <c>StartAsync</c>
/// ran, and the generation's state it found there.
/// </summary>
internal sealed class StartProbe(TestDatabase database, GenerationStamp stamp) : IHostedService
{
    public bool Started { get; private set; }

    public string? StateAtStart { get; private set; }

    public async Task StartAsync(CancellationToken cancellationToken)
    {
        Started = true;
        StateAtStart = await database.StateOfAsync(stamp);
    }

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}

/// <summary>A post-lease step that fails: the test's substitute for a failed migration step.</summary>
internal sealed class FailingSteps : IExclusiveMigrationSteps
{
    public Task RunAsync(CancellationToken cancellationToken) =>
        throw new InvalidOperationException("the test's post-lease step failed");
}
