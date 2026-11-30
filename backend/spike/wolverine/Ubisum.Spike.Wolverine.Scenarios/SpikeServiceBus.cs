using Testcontainers.ServiceBus;
using Ubisum.Spike.Wolverine.Capabilities;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// The broker for the scenarios of X → Y: the Azure Service Bus emulator (Microsoft's image and its SQL Server; on
/// mcr.microsoft.com - CI and a PC with Docker, not Claude's workspace), or a real namespace when the environment variable
/// <c>UBI_SPIKE_ASB</c> holds its connection string (a SAS one; the measurement of 01.12 on a temporary namespace).
/// </summary>
public sealed class SpikeServiceBus : IAsyncLifetime
{
    private static readonly string? RealNamespace = Environment.GetEnvironmentVariable("UBI_SPIKE_ASB");

    private readonly ServiceBusContainer? _container = RealNamespace is null
        ? new ServiceBusBuilder("mcr.microsoft.com/azure-messaging/servicebus-emulator:latest")
            .WithAcceptLicenseAgreement(true)
            .Build()
        : null;

    public string ConnectionString => RealNamespace ?? _container!.GetConnectionString();

    /// <summary>The emulator serves management on a port of its own; a real namespace on the same connection string.</summary>
    public string ManagementConnectionString => RealNamespace ?? _container!.GetHttpConnectionString();

    /// <summary>The broker for one scenario: its own topic for <c>EvidenceRequested</c>, so scenarios share no subscription.</summary>
    public CapabilitiesHost.ServiceBus NewBus() =>
        new(ConnectionString, ManagementConnectionString, $"evidence-requested-{Guid.NewGuid():N}"[..27]);

    public async ValueTask InitializeAsync()
    {
        if (_container is not null)
        {
            await _container.StartAsync(CancellationToken.None);
        }
    }

    public async ValueTask DisposeAsync()
    {
        if (_container is not null)
        {
            await _container.DisposeAsync();
        }
    }
}
