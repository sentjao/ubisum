using Marten;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability whose lease and migrations the host runs (Kernel spec 4.11, 11.1): its name, its database as its section
/// gave it at registration — the lease signs in as the capability's runtime role, the migrations as its DDL role — and
/// its store, whose objects the migrations apply.
/// </summary>
internal record LeasedCapability(string Name, CapabilityDatabase Database, CapabilityDdlDatabase Ddl, IDocumentStore Store);

/// <summary>The same, found by its capability's type: the capability's own post-lease steps take it (row 1.12c, point 2).</summary>
/// <typeparam name="TCapability">The capability: <c>Incident</c>.</typeparam>
internal sealed record LeasedCapability<TCapability>(string Name, CapabilityDatabase Database, CapabilityDdlDatabase Ddl, IDocumentStore Store)
    : LeasedCapability(Name, Database, Ddl, Store)
    where TCapability : Capability;
