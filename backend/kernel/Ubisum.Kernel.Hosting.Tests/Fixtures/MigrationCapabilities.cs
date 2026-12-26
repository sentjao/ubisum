using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

// The start's migration's capabilities, one per test: each needs a database of its own.

public interface IFirstStartStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "first-start";
}

/// <summary>With a table of its own: the first start makes it.</summary>
public sealed class FirstStart : Capability<IFirstStartStore>
{
    protected override void Storage(StorageMap map) =>
        Visits.Declare(map);
}

public interface ISecondStartStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "second-start";
}

/// <summary>With a table of its own: the second start finds it as declared.</summary>
public sealed class SecondStart : Capability<ISecondStartStore>
{
    protected override void Storage(StorageMap map) =>
        Visits.Declare(map);
}

public interface IRemovedColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "removed-column";
}

public sealed class RemovedColumn : TestCapability<IRemovedColumnStore>;

public interface IAddedColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "added-column";
}

public sealed class AddedColumn : TestCapability<IAddedColumnStore>;

public interface IUniqueIndexStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "unique-index";
}

public sealed class UniqueIndex : TestCapability<IUniqueIndexStore>;

public interface IChangedFunctionStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "changed-function";
}

public sealed class ChangedFunction : TestCapability<IChangedFunctionStore>;

public interface INotNullColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "not-null-column";
}

public sealed class NotNullColumn : TestCapability<INotNullColumnStore>;

public interface IChangedColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "changed-column";
}

public sealed class ChangedColumn : TestCapability<IChangedColumnStore>;

public interface ITwoStartsStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "two-starts";
}

public sealed class TwoStarts : TestCapability<ITwoStartsStore>;

public interface IHeldLockStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "held-lock";
}

public sealed class HeldLock : TestCapability<IHeldLockStore>;

public interface INewerGenerationStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "newer-generation";
}

public sealed class NewerGeneration : TestCapability<INewerGenerationStore>;

public interface IRolledBackStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "rolled-back";
}

public sealed class RolledBack : TestCapability<IRolledBackStore>;

public interface IEntraMigrationStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "entra-migration";
}

public sealed class EntraMigration : TestCapability<IEntraMigrationStore>;
