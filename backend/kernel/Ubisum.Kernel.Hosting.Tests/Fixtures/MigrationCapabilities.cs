using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

// The start's migration's capabilities, one per test: each needs a database of its own.

public interface IFirstStartStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "first-start";
}

public sealed class FirstStart : Capability<IFirstStartStore>;

public interface ISecondStartStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "second-start";
}

public sealed class SecondStart : Capability<ISecondStartStore>;

public interface IRemovedColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "removed-column";
}

public sealed class RemovedColumn : Capability<IRemovedColumnStore>;

public interface IAddedColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "added-column";
}

public sealed class AddedColumn : Capability<IAddedColumnStore>;

public interface IUniqueIndexStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "unique-index";
}

public sealed class UniqueIndex : Capability<IUniqueIndexStore>;

public interface IChangedFunctionStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "changed-function";
}

public sealed class ChangedFunction : Capability<IChangedFunctionStore>;

public interface INotNullColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "not-null-column";
}

public sealed class NotNullColumn : Capability<INotNullColumnStore>;

public interface IChangedColumnStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "changed-column";
}

public sealed class ChangedColumn : Capability<IChangedColumnStore>;

public interface ITwoStartsStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "two-starts";
}

public sealed class TwoStarts : Capability<ITwoStartsStore>;

public interface IHeldLockStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "held-lock";
}

public sealed class HeldLock : Capability<IHeldLockStore>;

public interface INewerGenerationStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "newer-generation";
}

public sealed class NewerGeneration : Capability<INewerGenerationStore>;

public interface IRolledBackStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "rolled-back";
}

public sealed class RolledBack : Capability<IRolledBackStore>;

public interface IEntraMigrationStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "entra-migration";
}

public sealed class EntraMigration : Capability<IEntraMigrationStore>;
