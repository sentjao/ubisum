using Testcontainers.ServiceBus;
using Ubisum.Spike.Wolverine.Capabilities;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// The Azure Service Bus emulator (Microsoft's image and its SQL Server) for the scenarios of X → Y through the broker.
/// Its images are on mcr.microsoft.com: these scenarios run in CI and on the author's PC, not in Claude's workspace.
/// </summary>
public sealed class SpikeServiceBus : IAsyncLifetime
{
    private readonly ServiceBusContainer _container =
        new ServiceBusBuilder("mcr.microsoft.com/azure-messaging/servicebus-emulator:latest")
            .WithAcceptLicenseAgreement(true)
            .Build();

    public string ConnectionString => _container.GetConnectionString();

    public string ManagementConnectionString => _container.GetHttpConnectionString();

    /// <summary>The broker for one scenario: its own topic for <c>EvidenceRequested</c>, so scenarios share no subscription.</summary>
    public CapabilitiesHost.ServiceBus NewBus() =>
        new(ConnectionString, ManagementConnectionString, $"evidence-requested-{Guid.NewGuid():N}"[..27]);

    public async ValueTask InitializeAsync() => await _container.StartAsync(CancellationToken.None);

    public async ValueTask DisposeAsync() => await _container.DisposeAsync();
}
