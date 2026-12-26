using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Testing;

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

/// <summary>
/// A plain service whose stop looks at its capability's gate and database: the gate's two answers and the advisory
/// locks held at that moment.
/// </summary>
internal sealed class StopProbe(TestDatabase database, ICapabilityAdmission gate) : IHostedService
{
    public bool? IsOpenAtStop { get; private set; }

    public bool? MayReadAtStop { get; private set; }

    public IReadOnlyList<string> LocksAtStop { get; private set; } = [];

    public Task StartAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public async Task StopAsync(CancellationToken cancellationToken)
    {
        IsOpenAtStop = gate.IsOpen;
        MayReadAtStop = gate.WaitAsync(cancellationToken).IsCompletedSuccessfully;
        LocksAtStop = await database.AdvisoryLocksAsync();
    }
}

/// <summary>The test's action as a service's start: after the start step, before the leases' runs.</summary>
internal sealed class OnStart(Func<Task> action) : IHostedService
{
    public Task StartAsync(CancellationToken cancellationToken) => action();

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}

/// <summary>A post-lease step that fails: the test's substitute for a failed migration step.</summary>
internal sealed class FailingSteps<TCapability> : IExclusiveMigrationSteps<TCapability>
    where TCapability : Capability
{
    public Task RunAsync(CancellationToken cancellationToken) =>
        throw new InvalidOperationException("the test's post-lease step failed");
}

/// <summary>
/// The capability's own post-lease steps after the test's action: what happens between the start and the admission —
/// an object dropped by hand, a table locked by another session.
/// </summary>
internal sealed class FirstThenSteps<TCapability>(Func<Task> first, IExclusiveMigrationSteps steps) : IExclusiveMigrationSteps<TCapability>
    where TCapability : Capability
{
    public async Task RunAsync(CancellationToken cancellationToken)
    {
        await first();
        await steps.RunAsync(cancellationToken);
    }

    /// <summary>The release <paramref name="release"/>, with <paramref name="first"/> run before the capability's own steps.</summary>
    public static Action<HostApplicationBuilder> With(Action<HostApplicationBuilder> release, Func<Task> first) =>
        builder =>
        {
            release(builder);
            builder.Services.AddSingleton<IExclusiveMigrationSteps<TCapability>>(services =>
                new FirstThenSteps<TCapability>(first, ActivatorUtilities.CreateInstance<ExclusiveMigrationSteps<TCapability>>(services)));
        };
}

/// <summary>No post-lease steps: a test of the start alone, which step 0 would otherwise follow.</summary>
internal sealed class NoSteps<TCapability> : IExclusiveMigrationSteps<TCapability>
    where TCapability : Capability
{
    public Task RunAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    /// <summary>The release <paramref name="release"/>, with <typeparamref name="TCapability"/>'s steps none.</summary>
    public static Action<HostApplicationBuilder> With(Action<HostApplicationBuilder> release) =>
        builder =>
        {
            release(builder);
            builder.Services.AddSingleton<IExclusiveMigrationSteps<TCapability>, NoSteps<TCapability>>();
        };
}
