using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

// The integration tests' capabilities, one per test: a capability's name is its marker's, fixed at compile time, and
// each test needs a database of its own.

public interface IOneHostStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "one-host";
}

public sealed class OneHost : TestCapability<IOneHostStore>;

public interface IStartOrderStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "start-order";
}

public sealed class StartOrder : TestCapability<IStartOrderStore>;

public interface IStaleReplicaStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "stale-replica";
}

public sealed class StaleReplica : TestCapability<IStaleReplicaStore>;

public interface IForeignRevisionStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "foreign-revision";
}

public sealed class ForeignRevision : TestCapability<IForeignRevisionStore>;

public interface IOlderStampStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "older-stamp";
}

public sealed class OlderStamp : TestCapability<IOlderStampStore>;

public interface ILostLeaseStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "lost-lease";
}

public sealed class LostLease : TestCapability<ILostLeaseStore>;

public interface IFailingStepStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "failing-step";
}

public sealed class FailingStep : TestCapability<IFailingStepStore>;

public interface IOrdinaryStopStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "ordinary-stop";
}

public sealed class OrdinaryStop : TestCapability<IOrdinaryStopStore>;

public interface IEntraLeaseStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "entra-lease";
}

public sealed class EntraLease : TestCapability<IEntraLeaseStore>;

public interface IHandoverStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "handover";
}

public sealed class Handover : TestCapability<IHandoverStore>;
