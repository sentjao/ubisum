using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>What most tests need: a capability that keeps nothing of its own.</summary>
public abstract class TestCapability<TStore> : Capability<TStore>
    where TStore : class, ICapabilityStore
{
    protected override void Storage(StorageMap map)
    {
    }
}

/// <summary>Capabilities as a capability declares itself (Kernel spec 1.9): a marker with its name, and a class naming it.</summary>
public interface IDeviceConnectivityStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "device-connectivity";
}

public sealed class DeviceConnectivity : TestCapability<IDeviceConnectivityStore>;

public interface IIncidentStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "incident";
}

public sealed class Incident : TestCapability<IIncidentStore>;

/// <summary>A second marker of the name <c>incident</c>.</summary>
public interface ISecondIncidentStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "incident";
}

/// <summary>A second capability of the name <c>incident</c>, under a marker of its own.</summary>
public sealed class SecondIncident : TestCapability<ISecondIncidentStore>;

/// <summary>A second capability that names <see cref="IIncidentStore"/>.</summary>
public sealed class IncidentCopy : TestCapability<IIncidentStore>;

/// <summary>A row of the table <c>visits</c>.</summary>
public sealed record VisitRow(Guid Id, string Visitor);

public interface IVisitsStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "visits";
}

/// <summary>A capability with a table of its own.</summary>
public sealed class Visits : Capability<IVisitsStore>
{
    protected override void Storage(StorageMap map) =>
        Declare(map);

    public static void Declare(StorageMap map) =>
        map.Table<VisitRow>("visits", table => table
            .KeyColumn("id", row => row.Id)
            .Column("visitor", row => row.Visitor));
}

public interface IKeylessStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "keyless";
}

/// <summary>A capability whose table has no key, which the storage map refuses.</summary>
public sealed class Keyless : Capability<IKeylessStore>
{
    protected override void Storage(StorageMap map) =>
        map.Table<VisitRow>("visits", table => table.Column("visitor", row => row.Visitor));
}
