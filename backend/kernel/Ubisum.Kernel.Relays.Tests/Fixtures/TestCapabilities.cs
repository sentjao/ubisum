using Ubisum.Kernel.Hosting;
using Ubisum.Kernel.Storage;
using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

public interface IDoorsStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "doors";
}

/// <summary>A capability with grains, with a link of each form.</summary>
public sealed class Doors : GrainCapability<IDoorsStore>
{
    protected override void Storage(StorageMap map)
    {
    }

    protected override void MapRelays(RelayMap relays)
    {
        relays.Http<DoorReported, IDoorGrain>(
            path: "/doors/report", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.ReportAsync(m));
        relays.Http<DoorReported, IDoorGrain, DoorReading>(
            path: "/doors/last-reading", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.LastReadingAsync(m));
    }
}

public interface IWindowsStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "windows";
}

/// <summary>A second one, whose gate the tests leave closed.</summary>
public sealed class Windows : GrainCapability<IWindowsStore>
{
    protected override void Storage(StorageMap map)
    {
    }

    protected override void MapRelays(RelayMap relays) =>
        relays.Http<DoorReported, IDoorGrain>(
            path: "/windows/report", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.ReportAsync(m));
}

public interface IGatesStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "gates";
}

/// <summary>A third one, with a path of <see cref="Doors"/>.</summary>
public sealed class Gates : GrainCapability<IGatesStore>
{
    protected override void Storage(StorageMap map)
    {
    }

    protected override void MapRelays(RelayMap relays) =>
        relays.Http<DoorReported, IDoorGrain>(
            path: "/doors/report", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.ReportAsync(m));
}

public interface INoticesStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "notices";
}

/// <summary>A capability without grains.</summary>
public sealed class Notices : Capability<INoticesStore>
{
    protected override void Storage(StorageMap map)
    {
    }
}
