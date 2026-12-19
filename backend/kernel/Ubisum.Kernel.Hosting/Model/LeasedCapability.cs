using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability whose lease the host runs (Kernel spec 4.11): its name, and its database as its section gave it at
/// registration — the lease signs in as the capability's runtime role, on its own connection.
/// </summary>
internal sealed record LeasedCapability(string Name, CapabilityDatabase Database);
