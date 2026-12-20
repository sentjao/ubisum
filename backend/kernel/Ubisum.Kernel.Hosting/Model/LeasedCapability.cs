using Marten;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability whose lease and start's migration the host runs (Kernel spec 4.11, 11.1): its name, its database as its
/// section gave it at registration — the lease signs in as the capability's runtime role, the migration as its DDL
/// role — and its store, whose objects the migration applies.
/// </summary>
internal sealed record LeasedCapability(string Name, CapabilityDatabase Database, CapabilityDdlDatabase Ddl, IDocumentStore Store);
