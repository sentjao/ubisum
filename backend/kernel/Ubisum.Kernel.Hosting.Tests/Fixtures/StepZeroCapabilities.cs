using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting.Tests;

// Post-lease step 0's capabilities, one per test: each needs a database of its own.

public interface IStepZeroUniqueIndexStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-unique-index";
}

public sealed class StepZeroUniqueIndex : TestCapability<IStepZeroUniqueIndexStore>;

public interface IStepZeroForeignKeyStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-foreign-key";
}

public sealed class StepZeroForeignKey : TestCapability<IStepZeroForeignKeyStore>;

public interface IStepZeroCheckStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-check";
}

public sealed class StepZeroCheck : TestCapability<IStepZeroCheckStore>;

public interface IStepZeroFunctionStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-function";
}

public sealed class StepZeroFunction : TestCapability<IStepZeroFunctionStore>;

public interface IStepZeroAgainStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-again";
}

public sealed class StepZeroAgain : TestCapability<IStepZeroAgainStore>;

public interface IStepZeroRecreatedStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-recreated";
}

public sealed class StepZeroRecreated : TestCapability<IStepZeroRecreatedStore>;

public interface IStepZeroFailingStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-failing";
}

public sealed class StepZeroFailing : TestCapability<IStepZeroFailingStore>;

public interface IStepZeroTransientStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-transient";
}

public sealed class StepZeroTransient : TestCapability<IStepZeroTransientStore>;

public interface IStepZeroFirstOfTwoStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-first-of-two";
}

public sealed class StepZeroFirstOfTwo : TestCapability<IStepZeroFirstOfTwoStore>;

public interface IStepZeroSecondOfTwoStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "step-zero-second-of-two";
}

public sealed class StepZeroSecondOfTwo : TestCapability<IStepZeroSecondOfTwoStore>;
