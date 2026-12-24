using Microsoft.Extensions.Hosting;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// Fails the start of a host that carries a <see cref="GrainCapability{TStore}"/> and has not mapped its routes (Kernel
/// spec 1.10; the author, 23.12): it would become ready, replace the old revision and answer every batch 404.
/// </summary>
internal sealed class RelayRoutesCheck(RelayRoutes routes) : IHostedLifecycleService
{
    /// <summary>The host's first step, before any lease or migration.</summary>
    public Task StartingAsync(CancellationToken cancellationToken) => routes.AreMapped
        ? Task.CompletedTask
        : throw new StartRefusedException(
            "The host has a capability with grains and does not map its routes: add app.MapKernelRelays() to Program.cs (Kernel spec 1.10)");

    public Task StartAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StartedAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StoppingAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;

    public Task StoppedAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}
