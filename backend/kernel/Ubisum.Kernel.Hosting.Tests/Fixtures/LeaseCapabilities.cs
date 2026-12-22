using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

// The integration tests' capabilities, one per test: a capability's name is its marker's, fixed at compile time, and
// each test needs a database of its own.

public interface IOneHostStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "one-host";
}

public sealed class OneHost : Capability<IOneHostStore>;

public interface IStartOrderStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "start-order";
}

public sealed class StartOrder : Capability<IStartOrderStore>;

public interface IStaleReplicaStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "stale-replica";
}

public sealed class StaleReplica : Capability<IStaleReplicaStore>;

public interface IForeignRevisionStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "foreign-revision";
}

public sealed class ForeignRevision : Capability<IForeignRevisionStore>;

public interface IOlderStampStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "older-stamp";
}

public sealed class OlderStamp : Capability<IOlderStampStore>;

public interface ILostLeaseStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "lost-lease";
}

public sealed class LostLease : Capability<ILostLeaseStore>;

public interface IFailingStepStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "failing-step";
}

public sealed class FailingStep : Capability<IFailingStepStore>;

public interface IOrdinaryStopStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "ordinary-stop";
}

public sealed class OrdinaryStop : Capability<IOrdinaryStopStore>;

public interface IEntraLeaseStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "entra-lease";
}

public sealed class EntraLease : Capability<IEntraLeaseStore>;

public interface IHandoverStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "handover";
}

public sealed class Handover : Capability<IHandoverStore>;
