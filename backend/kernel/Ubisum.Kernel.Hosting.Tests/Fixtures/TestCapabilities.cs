using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>Capabilities as a capability declares itself (Kernel spec 1.9): a marker with its name, and a class naming it.</summary>
public interface IDeviceConnectivityStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "device-connectivity";
}

public sealed class DeviceConnectivity : Capability<IDeviceConnectivityStore>;

public interface IIncidentStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "incident";
}

public sealed class Incident : Capability<IIncidentStore>;

/// <summary>A second marker of the name <c>incident</c>.</summary>
public interface ISecondIncidentStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "incident";
}

/// <summary>A second capability of the name <c>incident</c>, under a marker of its own.</summary>
public sealed class SecondIncident : Capability<ISecondIncidentStore>;

/// <summary>A second capability that names <see cref="IIncidentStore"/>.</summary>
public sealed class IncidentCopy : Capability<IIncidentStore>;
